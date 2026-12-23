// Every measured number the pictures show. The table under "Speed" in README.md has the same ones: change both, then draw the
// pictures again with make_assets.py. Seconds, the middle of five runs.
export const races = {
  gpu: { ours: 9.8, theirs: 8.7 },        // an ordinary film of 28 seconds, encoded on the card
  processor: { ours: 17.3, theirs: 16.7 }, // the same film, encoded with x264
  circles: { ours: 8.2, theirs: 25.8 }, // the stress test of fframes: 99,000 circles at 4K, 300 frames
}
/** Whether `a` is clearly less than `b`: a few percent is a tie on a busy PC. */
export const clearly = (a, b) => a * 1.15 < b
/** From an edit to a new picture of that film. */
export const redraw = 0.2
export const seconds = (n) => `${Number.isInteger(n) ? n : n.toFixed(1)} s`
