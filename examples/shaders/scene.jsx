// Four shaders in one picture: cloth, threads, letters filled with light, and drops that float in front of them.
import { Color, Easing } from 'bloodyframes'
import { shader } from 'bloodyframes/shaders'
import silk from './silk.glsl'
import drop from './drop.glsl'

const Silk = shader(silk)
const Drop = shader(drop, { transparent: true })

const Threads = shader(`
uniform float pull;
uniform vec4 ends[2];

void mainImage(out vec4 color, in vec2 coord) {
    vec2 p = coord / iResolution.xy;
    float light = 0.0;
    for (int i = 0; i < 28; i++) {
        float n = float(i) / 27.0 - 0.5;
        float knot = 0.12 + pow(abs(p.x - 0.42), 1.4) * 1.5;
        float y = 0.5 + n * knot * pull + 0.07 * sin(p.x * (5.0 + 3.0 * n) + iTime * 0.9 + n * 5.0) * pull;
        float away = abs(p.y - y) * iResolution.y;
        light += exp(-away * 0.75) + 0.05 * exp(-away * 0.07);
    }
    vec4 c = mix(ends[0], ends[1], p.x);
    float fade = smoothstep(0.0, 0.25, p.x) * smoothstep(1.0, 0.75, p.x);
    color = vec4(c.rgb, c.a * fade * (1.0 - exp(-light)));
}`, { transparent: true })

// The same idea in the form Skia uses.
const Foil = shader(`
uniform float3 iResolution;
uniform float iTime;
uniform half4 low;
uniform half4 high;

half4 main(float2 coord) {
    float2 p = coord / iResolution.y;
    float bend = p.x * 1.4 + p.y * 1.1 + 0.35 * sin(p.y * 3.0 + iTime * 0.8) + 0.2 * sin(p.x * 4.0 - iTime);
    half band = half(0.5 + 0.5 * sin(bend * 3.0 - iTime * 1.1));
    half glint = pow(half(0.5 + 0.5 * sin(bend * 1.5 - iTime * 1.6)), 24.0);
    return half4(saturate(mix(low.rgb, high.rgb, band) + glint * 0.6), 1.0);
}`)

export default {
  fps: 30, width: 1920, height: 1080, duration: 6, background: '#12081f',
  render: (frame) => {
    const rise = frame.animate([{ at: 0.2, duration: 1.4, from: 0, to: 1, ease: Easing.EaseOut }])
    const words = { 'font-family': 'Georgia', 'font-style': 'italic', 'font-weight': 700, 'font-size': 270, x: 130 }
    return (
      <>
        <Silk frame={frame} width={1920} height={1080} uniforms={{ deep: '#1c0d33', warm: '#ff5b3a', cool: '#16a5a0' }} />
        <Threads frame={frame} y={90} width={1920} height={900} opacity={0.85}
          uniforms={{ pull: 0.4 + 0.6 * rise, ends: [Color.hex('#ffd9a8'), Color.hex('#7ff0e2')] }} />
        <mask id="words">
          <text {...words} y={500 + 60 * (1 - rise)} fill="#fff" opacity={rise}>Made</text>
          <text {...words} y={760 + 110 * (1 - rise)} fill="#fff" opacity={rise}>of light</text>
        </mask>
        <g mask="url(#words)"><Foil frame={frame} y={200} width={1920} height={640} uniforms={{ low: '#ff8a5c', high: '#fff3dc' }} /></g>
        <Drop frame={frame} x={940} y={120} width={840} height={840} />
        <text x={142} y={880} font-family="Segoe UI" font-size={36} fill="#ffe9d0" opacity={0.85 * rise}>Four shaders in one SVG picture</text>
      </>
    )
  },
}
