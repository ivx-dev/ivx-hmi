// The plugin's panel, in the native Frame: what `ivx` has is in ivi-core/web/ivx.js. No network, and no file but those here.
const count = document.getElementById("count")
const play = document.getElementById("play")

ivx.look({line: "Counting"})
// Two faces: in a third of the screen the one thing that a person does here, from two thirds on all of it. The room is the
// shell's word and no width; what is chosen or open is in the state.
ivx.addEventListener("state", () => {
    const simple = ivx.room === "third"
    count.hidden = simple
    count.textContent = ivx.state.count ?? ""
    play.textContent = simple ? `Add one to ${ivx.state.count ?? 0}` : "Add one"
    play.disabled = !ivx.available
})
play.onclick = () => ivx.call("add", {more: 1}).catch(() => ivx.look({line: "No answer: nobody knows whether it was added"}))
