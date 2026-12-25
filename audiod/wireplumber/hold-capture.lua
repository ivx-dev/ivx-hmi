-- IVX Audio Manager (AUD): a stream is linked to a microphone only while ivx-audiod has granted its owner a route
-- (IVX-AUD 9; ivx-hmi audio/CaptureGraph.h has the words that pass between the two). Not in an image yet.
--
-- After the target is found and before it is linked: what records the car's own sound has a sink for its target and goes
-- on; what would hear the cabin is held, without an error to its client, and is linked by a rescan once it is permitted.

lutils = require ("linking-utils")
log = Log.open_topic ("s-ivx-capture")

Script.async_activation = true

permitted = {}  -- object.serial -> true
owner = nil     -- the client's id that said so
events = nil    -- the standard event source, from the first event

function microphone (class)
  return class ~= nil and (class:find ("^Audio/Source") ~= nil or class == "Audio/Duplex")
end

-- Whoever hears and may not, does not. What may and does not yet, is looked at again.
function apply ()
  if events == nil then return end
  local om = events:call ("get-object-manager", "session-item")
  for link in om:iterate { type = "SiLink" } do
    local props = link.properties
    local si = om:lookup { type = "SiLinkable", Constraint { "id", "=", props ["in.item.id"], type = "gobject" } }
    if si and microphone (props ["target.media.class"]) and not permitted [node_serial (si)] then
      lutils:get_flags (si.id).peer_id = nil
      link:remove ()
      log:info (si, "no longer permitted: unlinked")
    end
  end
  events:call ("schedule-rescan", "linking")
end

function node_serial (si)
  local node = si:get_associated_proxy ("node")
  return node and tostring (node.properties ["object.serial"]) or ""
end

function permit (value)
  permitted, owner = {}, nil
  local who, streams = (value or ""):match ("^(%d+) %d+(.*)$")  -- the number between grows, and is no stream
  if who then
    owner = who
    for serial in streams:gmatch ("%d+") do permitted [serial] = true end
  end
  apply ()
  if value then hold:set (0, "holds", "Spa:String", value) end
end

clients = ObjectManager { Interest { type = "client" } }

hold = ImplMetadata ("ivx-capture")
hold:activate (Features.ALL, function (_, e)
  if e then
    Script:finish_activation_with_error ("failed to activate the ivx-capture metadata: " .. tostring (e))
    return
  end
  hold:connect ("changed", function (_, _, key, _, value)
    if key == "permit" then permit (value) end
  end)
  -- The service may have spoken between the metadata's appearance and the line above.
  local value = hold:find (0, "permit")
  if value then permit (value) end
  Script:finish_activation ()
end)

-- Who granted is gone: so is what it granted.
clients:connect ("object-removed", function (_, client)
  if owner == nil or tostring (client ["bound-id"]) ~= owner then return end
  log:notice ("ivx-audiod is gone: every microphone is held")
  permitted, owner = {}, nil
  apply ()
end)
clients:activate ()

SimpleEventHook {
  name = "ivx/hold-capture",
  after = { "linking/find-defined-target", "linking/find-media-role-target", "linking/find-filter-target",
            "linking/find-default-target", "linking/find-best-target", "linking/get-filter-from-target" },
  before = "linking/prepare-link",
  interests = {
    EventInterest { Constraint { "event.type", "=", "select-target" } },
  },
  execute = function (event)
    local source, om, si, si_props, si_flags, target = lutils:unwrap_select_target_event (event)
    events = source
    if si_props ["item.node.direction"] ~= "input" or not target then return end
    if not microphone (target.properties ["media.class"]) or permitted [node_serial (si)] then return end
    log:info (si, "held from the microphone: " .. tostring (si_props ["node.name"]))
    event:stop_processing ()
  end
}:register ()
