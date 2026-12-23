// The scene the explainer edits. Open it with `bf.exe preview examples/brand/runner.jsx`, change the size and save.
import { Runner, ink } from './blood.js'

export default {
  fps: 24, width: 640, height: 360, duration: 4, background: ink.ground,
  render: (frame) => (
    <Runner
      step={frame.index / 24}
      size="120" />
  ),
}
