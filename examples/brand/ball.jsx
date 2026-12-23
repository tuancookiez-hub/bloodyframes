const dots = Array.from({ length: 45 * 45 }, (_, n) =>
  [(n % 45) / 22 - 1, Math.floor(n / 45) / 22 - 1])

export default {
  fps: 20, width: 800, height: 450, duration: 3,
  background: '#0a0a0a',
  render: (frame) => {
    const turn = frame.seconds / 3 * 2 * Math.PI
    const round = ([x, y]) => x * x + y * y < 1
    return dots.filter(round).map(([x, y]) => {
      const front = Math.sqrt(1 - x * x - y * y)
      const side = x * Math.cos(turn) + y * Math.sin(turn)
      const light = Math.max(0, 0.4 * front + 0.7 * side)
      return <circle cx={400 + x * 200} cy={225 + y * 200}
        r={1 + 5 * light} fill="#dc1f3a" />
    })
  },
}
