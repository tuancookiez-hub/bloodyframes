// Text from system fonts and `media/`: families, weights, scripts, emoji, and text laid out by measuring.
import { ask } from 'bloodyframes'

const title = { family: 'Georgia, serif', size: 96, weight: 700 }
const body = { family: 'Segoe UI, sans-serif', size: 40 }
const story = 'Lines break where they fit, measured with the same kerning and ligatures the picture is drawn with. Words are never cut.'

const Text = ({ font, x, y, fill = '#1f2937', children }) => (
  <text x={x} y={y} fill={fill} font-family={font.family} font-size={font.size} font-weight={font.weight ?? 400}>{children}</text>
)
const Paragraph = ({ text, font, x, y, width, align }) => (
  ask('text', { ask: 'lines', text, ...font, width, align, lineHeight: 1.3 })
    .map((line) => <Text font={font} x={x + line.dx} y={y + line.dy}>{line.text}</Text>)
)

export default {
  fps: 30, width: 1920, height: 1080, duration: 3, background: '#fff7ed',
  render: (frame) => {
    const wide = frame.animate([{ at: 0, duration: 3, from: 420, to: 860 }])
    const headline = ask('text', { ask: 'fit', text: 'Avatar Waffles, a very long title', ...title, width: wide * 1.9, marker: '…' })
    const end = ask('text', { ask: 'width', text: headline, ...title })
    return (
      <>
        <Text font={title} x={120} y={160}>{headline}</Text>
        <rect x={120} y={185} width={end} height={6} fill="#ea580c" />
        {[300, 400, 500, 600, 700].map((weight, i) => (
          <Text font={{ family: 'Bahnschrift, Segoe UI, sans-serif', size: 56, weight }} x={120 + i * 330} y={290}>{`Weight ${weight}`}</Text>
        ))}
        <rect x={120} y={360} width={wide} height={330} rx={16} fill="#ffedd5" />
        <Paragraph text={story} font={body} x={150} y={430} width={wide - 60} align="center" />
        <Text font={{ ...body, size: 52 }} x={1080} y={430}>Привет, Ελλάδα, Việt Nam</Text>
        <Text font={{ ...body, size: 52 }} x={1080} y={520}>你好 こんにちは 안녕하세요</Text>
        <Text font={{ ...body, size: 52 }} x={1080} y={610}>سلام عليكم 123 שלום</Text>
        <Text font={{ ...body, size: 72 }} x={1080} y={730}>🚀 👩‍🚀 👍🏽 ❤️ 1️⃣</Text>
        <text x={120} y={920} fill="#9a3412" font-family="Consolas, monospace" font-size={48} letter-spacing={6}>office, letter by letter</text>
      </>
    )
  },
}
