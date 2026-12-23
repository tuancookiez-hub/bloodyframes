// A small orrery on a studio table. The scene is built once; render() only moves its parts.
import { Easing, timeline } from 'bloodyframes'
import { Camera, Environment, Geometry, Light, Material, Node, Scene, deg } from 'bloodyframes/three'

const width = 1920, height = 1080
const brass = Material.metal('#e0a458', 0.24)
const enamel = Material.standard('#c8321f', { roughness: 0.32, clearcoat: 1 })
const walnut = Material.standard('#3a2418', { roughness: 0.5, clearcoat: 0.5, clearcoatRoughness: 0.25 })

const scene = new Scene({ environment: Environment.studio({ intensity: 0.9 }), background: '#e9e2d6', fog: { color: '#e9e2d6', near: 10, far: 28 } })
scene.add(
  Node.mesh(Geometry.floor(60, 60), Material.standard('#e9e2d6', { roughness: 0.9 })).shadows(false, true),
  Light.sun('#fff1dc', 2.6, [-3, 5, 3.4], { softness: 4 }),
)

// The base and the column are one profile each, turned on the lathe.
scene.add(
  Node.mesh(Geometry.lathe([[0, 0], [1.02, 0], [1.05, 0.03], [1.05, 0.1], [0.98, 0.15], [0.9, 0.17], [0.86, 0.24], [0, 0.24]], 96), walnut),
  Node.mesh(Geometry.lathe([[0.3, 0.24], [0.3, 0.28], [0.16, 0.34], [0.08, 0.46], [0.06, 0.7], [0.1, 0.78], [0.06, 0.86], [0.05, 1.3], [0, 1.3]], 48), brass),
)
const sun = scene.add(Node.mesh(Geometry.sphere(0.34, 64, 32), Material.standard('#ffb347', { emissive: '#ff7a1a', emissiveIntensity: 1.6, roughness: 0.6 })).at(0, 1.62, 0))

// An arm holds its planet up at the end of a bent rod.
const arm = (reach, y, size, material) => {
  const turning = scene.add(Node.group().at(0, y, 0))
  turning.add(
    Node.mesh(Geometry.cylinder(0.1, 0.1, 0.07, 32), brass),
    Node.mesh(Geometry.tube([[0, 0, 0], [reach - 0.12, 0, 0], [reach - 0.04, 0.03, 0], [reach, 0.12, 0], [reach, 1.62 - y, 0]], 0.02), brass),
  )
  const planet = turning.add(Node.mesh(Geometry.sphere(size, 48, 24), material).at(reach, 1.62 - y, 0))
  return { turning, planet }
}
const inner = arm(0.72, 1.12, 0.09, Material.metal('#cfd3d6', 0.35))
const earth = arm(1.28, 1.0, 0.17, enamel)
const outer = arm(1.95, 0.88, 0.24, Material.standard('#2f5d62', { roughness: 0.35, clearcoat: 1 }))
outer.planet.add(Node.mesh(Geometry.ring(0.32, 0.46, 96), Material.standard('#e8c48a', { roughness: 0.4, side: 'double' })).turn(deg(-81), 0.06, 0))
const moon = earth.planet.add(Node.mesh(Geometry.sphere(0.05), Material.standard('#f4efe6')))

const view = timeline([{ at: 0, until: 6, from: 24, to: -16, ease: Easing.EaseInOut }])
const shown = timeline([{ at: 0.6, duration: 0.7, from: 0, to: 1, ease: Easing.EaseOut }])

export default {
  fps: 30, width, height, duration: 6,
  render: (frame) => {
    const t = frame.seconds
    sun.rotation = [0, t * 0.3, 0]
    inner.turning.rotation = [0, 2.2 + t * 1.3, 0]
    earth.turning.rotation = [0, -0.5 + t * 0.55, 0]
    outer.turning.rotation = [0, 2.6 + t * 0.25, 0]
    moon.position = [Math.cos(t * 3) * 0.3, 0.06, Math.sin(t * 3) * 0.3]

    const camera = Camera.perspective(30).orbit([0, 1.02, 0], 7.4, frame.animate(view), 17).focusOn(earth.planet, 5)
    const at = camera.project(earth.planet, width, height), size = camera.pixelSize(earth.planet, 0.17, height)
    const [x, y] = [at.x + size * 0.8, at.y - size * 0.8]
    return (
      <>
        {scene.image({ camera, width, height, bloom: { strength: 0.25, threshold: 1.1 } })}
        <g opacity={frame.animate(shown)} fill="none" stroke="#1c1612" stroke-width="3">
          <path d={`M${x} ${y}l70 -70h190`} />
          <circle cx={x} cy={y} r="6" fill="#1c1612" />
          <text x={x + 74} y={y - 88} font-family="DM Sans" font-size="44" fill="#1c1612" stroke="none">Earth</text>
          <text x={x + 74} y={y - 34} font-family="DM Sans" font-size="26" fill="#1c1612" stroke="none">{`${(365.25 * t / 6).toFixed(0)} days`}</text>
        </g>
      </>
    )
  },
}
