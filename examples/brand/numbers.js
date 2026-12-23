// Every measured number the pictures show. The table under "Speed" in README.md has the same ones: change both, then draw the
// pictures again with make_assets.py. Seconds, the middle of seven runs.
export const races = {
  gpu: { ours: 6, theirs: 7.8 },          // an ordinary film of 28 seconds, encoded on the card
  processor: { ours: 10.7, theirs: 13.9 }, // the same film, encoded with x264
}
/** Whether `a` is clearly less than `b`: a few percent is a tie on a busy PC. */
export const clearly = (a, b) => a * 1.15 < b
/** From an edit to a new picture of that film. */
export const redraw = 0.2
export const seconds = (n) => `${n.toFixed(1)} s`
