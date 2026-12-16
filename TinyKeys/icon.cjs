// Render the original tray mark directly into PNG-compressed Windows icon sizes.
// No packages needed. Run "node icon.cjs" to regenerate the checked-in ICO.
const fs = require('node:fs'), z = require('node:zlib'), path = require('node:path')
const sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
function color(x, y, size) {
  // Squircle keycap, softly lit from the upper left.
  const edge = (x ** 4 + y ** 4) ** .25
  if (edge > .988) return null
  const k = Math.min(1, Math.max(0, .47 + .23*x + .42*y))
  const mix = (a,b,t) => a.map((c,i) => c + (b[i]-c)*t)
  let bg = mix([0,163,149],[6,46,82], k)
  if (edge > .943 && size >= 32) bg = mix(bg, [172,255,230], .26-.15*y)
  // Rounded upper eyelid, warm sun, and a spacebar-shaped horizon.
  const u = Math.abs(x)
  const width = size <= 20 ? .112 : .094
  if (y < width && y > -.455-width && u < .68+width) {
    let lo=0, hi=.68
    for (let j=0;j<10;j++) {
      const t=(lo+hi)/2
      if (t-u+(-.455+.455*(t/.68)**2-y)*1.968*t < 0) lo=t
      else hi=t
    }
    if (Math.hypot(u-hi,y+.455-.455*(hi/.68)**2) < width) return [247,255,252]
  }
  if (Math.hypot(x,y-.034) < (size <= 20 ? .238 : .223))
    return mix([255,240,157],[255,187,64], Math.max(0, Math.min(1, .46 + 2*y)))
  if (Math.hypot(Math.max(0,u-.398),y-.485) < width) return [223,255,243]
  return bg
}
function int(n) { const b = Buffer.alloc(4); b.writeUInt32BE(n); return b }
function chunk(name, data) {
  const body = Buffer.concat([Buffer.from(name),data])
  return Buffer.concat([int(data.length),body,int(z.crc32(body))])
}
function png(n) {
  const rows = Buffer.alloc(n*(4*n+1))
  const samples = n <= 64 ? 12 : 5
  for (let i=0;i<n;i++) for(let j=0;j<n;j++) {
    const c = [0,0,0]
    let count=0
    for (let sy=0;sy<samples;sy++) for(let sx=0;sx<samples;sx++) {
      const p = color(2*(j+(sx+.5)/samples)/n-1, 2*(i+(sy+.5)/samples)/n-1, n)
      if (!p) continue
      count++
      for(let k=0;k<3;k++) c[k] += p[k]
    }
    const offset = i*(4*n+1)+1+j*4
    for(let k=0;k<3;k++) rows[offset+k] = Math.round(c[k]/(count||1))
    rows[offset+3] = Math.round(255*count/samples**2)
  }
  return Buffer.concat([Buffer.from('89504e470d0a1a0a','hex'),
    chunk('IHDR',Buffer.concat([int(n),int(n),Buffer.from([8,6,0,0,0])])),
    chunk('IDAT',z.deflateSync(rows,{level:9})),chunk('IEND',Buffer.alloc(0))])
}
const header=Buffer.alloc(6+16*sizes.length)
header[2]=1
header[4]=sizes.length
let offset=header.length
const images=sizes.map((n,i)=>{
  const data=png(n), at=6+i*16
  header[at]=header[at+1]=n&255
  header[at+4]=1
  header[at+6]=32
  header.writeUInt32LE(data.length, at+8)
  header.writeUInt32LE(offset, at+12)
  offset+=data.length
  return data
})
fs.writeFileSync(path.join(__dirname,'../abox.ico'),Buffer.concat([header,...images]))
fs.writeFileSync(path.join(__dirname,'../icon.png'),images.at(-2))
