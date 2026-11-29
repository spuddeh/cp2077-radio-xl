/**
 * Scales straight RGBA pixels with a Lanczos-3 filter, the same filter Pillow's LANCZOS uses, so the
 * result does not depend on the browser. Colour is filtered premultiplied by alpha, so the colour of a
 * transparent pixel never reaches a visible one.
 */

const LOBES = 3

function lanczos(x: number): number {
  if (x === 0) return 1
  if (x <= -LOBES || x >= LOBES) return 0
  const px = Math.PI * x
  return (LOBES * Math.sin(px) * Math.sin(px / LOBES)) / (px * px)
}

/** For each output index along one axis: the first source index and the normalised weights. */
function weights(src: number, dst: number): { start: Int32Array; size: number; w: Float64Array } {
  const scale = src / dst
  const stretch = Math.max(1, scale)
  const support = LOBES * stretch
  const size = Math.ceil(support) * 2 + 1
  const start = new Int32Array(dst)
  const w = new Float64Array(dst * size)
  for (let i = 0; i < dst; i++) {
    const center = (i + 0.5) * scale
    const lo = Math.max(0, Math.floor(center - support))
    const hi = Math.min(src, Math.ceil(center + support))
    start[i] = lo
    let total = 0
    for (let j = lo; j < hi && j - lo < size; j++) {
      const v = lanczos((j + 0.5 - center) / stretch)
      w[i * size + (j - lo)] = v
      total += v
    }
    if (total !== 0) for (let k = 0; k < size; k++) w[i * size + k] /= total
  }
  return { start, size, w }
}

export function resizeRgba(
  rgba: Uint8Array | Uint8ClampedArray,
  width: number,
  height: number,
  outWidth: number,
  outHeight: number,
): Uint8Array {
  if (width === outWidth && height === outHeight) return Uint8Array.from(rgba)

  const pre = new Float64Array(width * height * 4)
  for (let i = 0; i < pre.length; i += 4) {
    const a = rgba[i + 3] / 255
    pre[i] = rgba[i] * a
    pre[i + 1] = rgba[i + 1] * a
    pre[i + 2] = rgba[i + 2] * a
    pre[i + 3] = rgba[i + 3]
  }

  const hw = weights(width, outWidth)
  const across = new Float64Array(outWidth * height * 4)
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < outWidth; x++) {
      const s = hw.start[x]
      const o = (y * outWidth + x) * 4
      for (let k = 0; k < hw.size; k++) {
        const v = hw.w[x * hw.size + k]
        if (v === 0) continue
        const p = (y * width + s + k) * 4
        across[o] += pre[p] * v
        across[o + 1] += pre[p + 1] * v
        across[o + 2] += pre[p + 2] * v
        across[o + 3] += pre[p + 3] * v
      }
    }
  }

  const vw = weights(height, outHeight)
  const out = new Uint8Array(outWidth * outHeight * 4)
  const clamp = (v: number) => (v <= 0 ? 0 : v >= 255 ? 255 : Math.round(v))
  for (let y = 0; y < outHeight; y++) {
    const s = vw.start[y]
    for (let x = 0; x < outWidth; x++) {
      let r = 0, g = 0, b = 0, a = 0
      for (let k = 0; k < vw.size; k++) {
        const v = vw.w[y * vw.size + k]
        if (v === 0) continue
        const p = ((s + k) * outWidth + x) * 4
        r += across[p] * v
        g += across[p + 1] * v
        b += across[p + 2] * v
        a += across[p + 3] * v
      }
      const o = (y * outWidth + x) * 4
      const alpha = clamp(a)
      out[o + 3] = alpha
      if (alpha === 0) continue
      const k = 255 / a
      out[o] = clamp(r * k)
      out[o + 1] = clamp(g * k)
      out[o + 2] = clamp(b * k)
    }
  }
  return out
}
