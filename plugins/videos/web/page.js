// On Home one line, and no player; the panel is film.js.
if (ivx.kind === "full") {
    await import("./film.js")
} else {
    const line = () => ivx.look({line: !ivx.named ? "none is set up in this car" : ivx.typing ? "Nina's own films" : "while the car is parked"})
    ivx.addEventListener("state", line)
    line()
}
