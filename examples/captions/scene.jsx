// One caption file in the four ways to show it, and one with a drawing of its own for some words.
import { CaptionMode, Captions } from 'bloodyframes/captions'

const place = (row) => ({ x: 120, y: 30 + row * 205, width: 1680, height: 170 })
const styled = (mode, row) => new Captions('speech.json', place(row)).font('DM Sans', 72).mode(mode)

const rows = [
  styled(CaptionMode.Highlight, 0).underline('#ffd166', 6),
  styled(CaptionMode.Karaoke, 1),
  styled(CaptionMode.Reveal, 2).spokenFill('#7dd3fc'),
  styled(CaptionMode.Word, 3).activeBackground('#e11d48', 14).activeFill('#fff'),
]
const own = styled(CaptionMode.Highlight, 4)

const sunset = (scope) => {
  const id = scope.id('sunset')
  return (
    <>
      <linearGradient id={id}><stop offset="0" stop-color="#f43f5e" /><stop offset="1" stop-color="#facc15" /></linearGradient>
      {scope.maskText(<rect width={scope.width} height={scope.height} fill={`url(#${id})`} />)}
    </>
  )
}

export default {
  fps: 30, width: 1920, height: 1080, duration: 5, background: '#1e293b',
  render: (frame) => (
    <>
      {rows.map((captions) => captions.render(frame))}
      {own.highlightWith(frame, (scope, text) => scope.word.metadata.effect === 'sunset'
        ? sunset(scope)
        : <g transform={`translate(0 ${-10 * Math.sin(scope.word.progress * Math.PI)})`}>{text}</g>)}
    </>
  ),
}
