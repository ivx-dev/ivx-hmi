// The plugin's panel, in the native Frame: what `ivx` has is in ivi-core/web/ivx.js. No network, and no file but those here.
const count = document.getElementById("count")
const play = document.getElementById("play")

ivx.look({line: "Counting"})
ivx.addEventListener("state", () => {
    count.textContent = ivx.state.count ?? ""
    play.disabled = !ivx.available
})
play.onclick = () => ivx.call("add", {more: 1}).catch(() => ivx.look({line: "No answer: nobody knows whether it was added"}))
