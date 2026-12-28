"use strict";
// The AI usage page of the CN4 screen. knUsageCommands mirrors a full repaint by usage_draw() in the
// R4 firmware (panel_usage.h); r4/tools/test-screen.py compares both outputs command by command.
const KN_USAGE_GLYPHS = typeof module === "object" && module.exports ? require("./usage-glyphs.js") : KN_USAGE_FONTS;
const KN_USAGE = {STALE:900, BACK:0xf7be, INK:0x18e3, MUTED:0x4a4a, TRACK:0xe73d, WARN:0xfe2d, DANGER:0xfcf2, ALERT:0xc985, OLD:0xce7a,
  ACCENTS:[0x8f18, 0x9e5f, 0xfe91, 0xfd99, 0xce7a], LEFT:20, COLUMN:138, STEP:166, CELL:156, BAR:46, PAD:10,
  BANDS:[[0, 1, 7], [1, 1, 5], [2, 1, 3], [3, 2, 2], [5, 2, 1], [7, 32, 0], [39, 2, 1], [41, 2, 2], [43, 1, 3], [44, 1, 5], [45, 1, 7]]};

function knUsageCommands(view) {
  const K = KN_USAGE, F = KN_USAGE_GLYPHS, u = view.data, whole = Math.floor, out = [`dim=${view.dim}`, `cls ${K.BACK}`];
  const fill = (x, y, w, h, color)=>out.push(`fill ${x},${y},${w},${h},${color}`);
  const mix = (ink, back, shade)=>{
    const part = (shift, mask)=>whole(((ink >> shift & mask) * shade + (back >> shift & mask) * (3 - shade) + 1) / 3);
    return part(11, 31) << 11 | part(5, 63) << 5 | part(0, 31);
  };
  const glyphs = (font, text)=>[...text].map(letter=>font.letters[letter.codePointAt(0)]).filter(Boolean);
  const width = (font, text)=>glyphs(font, text).reduce((sum, glyph)=>sum + glyph[0], 0);
  // The background is "from" up to the column "edge" and "back" after it.
  const write = (font, x, y, ink, text, from = K.BACK, edge = 0, back = K.BACK)=>{
    for (const [advance, hex] of glyphs(font, text)) {
      for (let i = 0; i < hex.length; i += 8) {
        const [a, dy, w, h] = [0, 2, 4, 6].map(at=>parseInt(hex.slice(i + at, i + at + 2), 16));
        const start = x + (a & 63), end = start + w, cut = Math.min(end, Math.max(start, edge));
        if (cut > start) fill(start, y + dy, cut - start, h, mix(ink, from, a >> 6));
        if (end > cut) fill(cut, y + dy, end - cut, h, mix(ink, back, a >> 6));
      }
      x += advance;
    }
    return x;
  };
  if (!u) {
    ["等待電腦傳送用量資料", "請在電腦執行 usage-feed"].forEach((text, i)=>
      write(F.small, 240 - whole(width(F.small, text) / 2), 114 + 24 * i, i ? K.MUTED : K.INK, text));
    return out;
  }
  const height = whole(222 / Math.max(2, u.cards.length)), stale = view.age >= K.STALE;
  const left = s=>{
    const d = whole(s / 86400), h = whole(s / 3600) % 24, m = whole(s / 60) % 60;
    return d > 1 ? `${d}天` : d ? `1天${h}小時` : h ? `${h}小時${m}分` : s ? `${m || 1}分` : "已重置";
  };
  ["5小時", "每週"].forEach((text, k)=>write(F.small, K.COLUMN + K.PAD + K.STEP * k, 14, K.MUTED, text));
  fill(K.LEFT, 14, 112, 17, K.BACK);
  if (stale) write(F.small, K.LEFT, 14, K.ALERT, `已過期 ${u.at}`);
  u.cards.forEach((card, i)=>{
    const y = 36 + height * i + whole((height - K.BAR) / 2);
    let name = card.name;
    while (width(F.name, name) > 112) name = name.slice(0, -1);
    fill(K.LEFT, y, 112, K.BAR, K.BACK);
    write(F.name, K.LEFT, card.ok ? y + 11 : y + 2, K.INK, name);
    if (!card.ok) write(F.small, K.LEFT, y + 27, K.ALERT, "讀不到用量");
    for (let kind = 0; kind < 2; kind++) {
      const x = K.COLUMN + K.STEP * kind, w = card.windows.find(item=>item.kind === kind);
      if (!w) { fill(x, y, K.CELL, K.BAR, K.BACK); continue; }
      const used = Math.min(100, w.used), end = x + (used ? Math.max(6, whole(K.CELL * used / 100)) : 0);
      const color = stale ? K.OLD : used >= 85 ? K.DANGER : used >= 60 ? K.WARN : K.ACCENTS[view.theme];
      for (const [row, rows, inset] of K.BANDS) {
        const from = x + inset, to = x + K.CELL - inset, edge = Math.min(to, Math.max(from, end));
        if (edge > from) fill(from, y + row, edge - from, rows, color);
        if (to > edge) fill(edge, y + row, to - edge, rows, K.TRACK);
      }
      const wait = w.left === null ? "" : left(Math.max(0, w.left - view.age));
      const next = write(F.big, x + K.PAD, y + 13, stale ? K.MUTED : K.INK, String(used), color, end, K.TRACK);
      write(F.small, next + 2, y + 20, K.MUTED, "%", color, end, K.TRACK);
      write(F.small, x + K.CELL - K.PAD - width(F.small, wait), y + 20, K.MUTED, wait, color, end, K.TRACK);
    }
  });
  return out;
}
// Made-up numbers for the preview. The website never sees the real ones.
function knUsageSample() {
  return {at:"16:52", cards:[
    {name:"Claude 1", ok:true, windows:[{kind:0, used:54, left:4560}, {kind:1, used:72, left:183600}]},
    {name:"Claude 2", ok:true, windows:[{kind:0, used:8, left:15300}, {kind:1, used:31, left:434000}]},
    {name:"Codex", ok:true, windows:[{kind:1, used:15, left:579600}]}]};
}
if (typeof module === "object" && module.exports) module.exports = {knUsageCommands, knUsageSample, KN_USAGE};
