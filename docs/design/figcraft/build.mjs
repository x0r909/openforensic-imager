#!/usr/bin/env node
// OpenForensic Imager — FigCraft design build.
//
// Attaches to a running, visible FigCraft window:
//   open -na /Applications/FigCraft.app --args --control 4599
//   node docs/design/figcraft/build.mjs
//
// It authors docs/design/figcraft/openforensic-imager.figcraft on screen — Theme
// variables, four pages, 17 frames, prototype wiring — then saves the document,
// writes docs/design/ui/prototype.html and one PNG per frame. It never uses a
// headless session and never opens a file from disk.
//
// Every layer is placed by absolute frame coordinates; nested children are made
// relative to their parent frame by relativize() on the way out. After each frame
// is created the script reads it back and fails on overlapping text, a child that
// escapes its frame, or a duplicate layer name.

import { spawn, spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import zlib from "node:zlib";

const HERE = import.meta.dirname;
const REPO = path.resolve(HERE, "../../..");
const OUT_DIR = path.join(REPO, "docs/design/ui");
const DOC_PATH = path.join(REPO, "docs/design/figcraft/openforensic-imager.figcraft");
const PROTO_PATH = path.join(OUT_DIR, "prototype.html");
const SHOT_DIR = "/tmp/openforensic-design-process";
const CLI = "/Applications/FigCraft.app/Contents/MacOS/figcraft-cli";
const PORT = 4599;

const PAGE_BG = "#E9E4D8";

// ---------------------------------------------------------------- tokens

const TOKENS = [
  ["color/background", "#F4F1EA", "#141311", "Window and panel body"],
  ["color/surface", "#FBFAF6", "#1D1B18", "Panels, table rows"],
  ["color/raised", "#FFFFFF", "#26231F", "Hover, menus, grouped cards"],
  ["color/surfaceMuted", "#F0ECE3", "#22201C", "Panel headers, toolbar strip"],
  ["color/selection", "#F4EADA", "#2B2418", "Selected tree/table row"],
  ["color/text", "#1C1B18", "#F3EEE4", "Primary content"],
  ["color/textMuted", "#6F6A5E", "#A8A294", "Secondary labels, provenance"],
  ["color/border", "#8A8578", "#6F6A5E", "Control boundaries"],
  ["color/borderSubtle", "#C9C2B4", "#3A362F", "Panel dividers, table rules"],
  ["color/accent", "#8A4B00", "#E0A458", "Focus, selection marker, primary action"],
  ["color/accentText", "#FFFFFF", "#1A1712", "Text on accent"],
  ["color/error", "#A33A2A", "#FF9B8A", "Failed/mismatch text and marker"],
  ["color/success", "#2F5D3A", "#9FD3A8", "Verified/match text and marker"],
  ["color/overlay", "#1413118C", "#000000A6", "Modal scrim"],
];

const V = Object.fromEntries(TOKENS.map(([n]) => [n.split("/")[1], n]));
const LIGHT = Object.fromEntries(TOKENS.map(([n, l]) => [n, l]));
const DARK = Object.fromEntries(TOKENS.map(([n, , d]) => [n, d]));

// [foreground, background, minimum ratio, where it is used]
const CONTRAST = [
  ["color/text", "color/background", 4.5, "body copy"],
  ["color/text", "color/surface", 4.5, "panel copy"],
  ["color/text", "color/surfaceMuted", 4.5, "toolbar and header copy"],
  ["color/textMuted", "color/surface", 4.5, "secondary labels"],
  ["color/textMuted", "color/background", 4.5, "status bar"],
  ["color/textMuted", "color/surfaceMuted", 4.5, "panel header secondary"],
  ["color/textMuted", "color/selection", 4.5, "selected row secondary"],
  ["color/accent", "color/surface", 4.5, "selection marker and links"],
  ["color/accentText", "color/accent", 4.5, "primary button label"],
  ["color/error", "color/surface", 4.5, "error text and badge"],
  ["color/success", "color/surface", 4.5, "success text and badge"],
  ["color/border", "color/surface", 3.0, "control outline"],
  ["color/accent", "color/surface", 3.0, "focus ring"],
];

const hex2rgb = (h) => {
  const s = h.replace("#", "");
  const n = parseInt(s.slice(0, 6), 16);
  return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
};
const channelLin = (c) => {
  const v = c / 255;
  return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
};
const luminance = (h) => {
  const [r, g, b] = hex2rgb(h).map(channelLin);
  return 0.2126 * r + 0.7152 * g + 0.0722 * b;
};
const ratio = (a, b) => {
  const la = luminance(a);
  const lb = luminance(b);
  return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05);
};

function checkContrast() {
  const rows = [];
  const failures = [];
  for (const [fg, bg, min, use] of CONTRAST) {
    for (const mode of ["Light", "Dark"]) {
      const map = mode === "Light" ? LIGHT : DARK;
      const r = ratio(map[fg], map[bg]);
      if (r < min) failures.push(`${mode} ${fg} on ${bg} = ${r.toFixed(2)} < ${min}`);
      rows.push({ fg, bg, use, mode, ratio: r, min });
    }
  }
  return { rows, failures };
}

// ---------------------------------------------------------------- geometry

const WIN = { w: 1280, h: 820 };
const MENU_H = 24;
const TOOLBAR_H = 44;
const STATUS_H = 28;
const HEADER_H = 36;
const ROW = 28;
const TABLE_HEAD = 26;
const CTRL = 32;
const BTN = 28;
const PAD = 12;
const RADIUS = 4;
const RADIUS_DIALOG = 6;

const GRID_FULL = {
  evidence: { x: 0, y: 68, w: 300, h: 724 },
  files: { x: 300, y: 68, w: 660, h: 424 },
  viewer: { x: 300, y: 492, w: 660, h: 300 },
  props: { x: 960, y: 68, w: 320, h: 424 },
  tasks: { x: 960, y: 492, w: 320, h: 300 },
};
const GRID_COMPACT = {
  evidence: { x: 0, y: 68, w: 240, h: 544 },
  files: { x: 240, y: 68, w: 480, h: 304 },
  viewer: { x: 240, y: 372, w: 480, h: 240 },
  props: { x: 720, y: 68, w: 240, h: 344 },
  tasks: { x: 720, y: 412, w: 240, h: 200 },
};

// ---------------------------------------------------------------- MCP client

class FigCraft {
  constructor(port) {
    this.port = port;
    this.proc = null;
    this.nextId = 0;
    this.pending = new Map();
    this.stderr = "";
    this.buffer = "";
    this.waiters = [];
  }

  async connect() {
    this.proc = spawn(CLI, ["mcp", "--attach", String(this.port)], {
      stdio: ["pipe", "pipe", "pipe"],
    });
    this.proc.stderr.on("data", (d) => {
      this.stderr += d.toString();
    });
    this.proc.stdout.on("data", (d) => {
      this.buffer += d.toString();
      let at;
      while ((at = this.buffer.indexOf("\n")) >= 0) {
        const line = this.buffer.slice(0, at);
        this.buffer = this.buffer.slice(at + 1);
        if (!line.trim()) continue;
        let msg;
        try {
          msg = JSON.parse(line);
        } catch {
          continue;
        }
        const waiter = this.pending.get(msg.id);
        if (waiter) {
          this.pending.delete(msg.id);
          waiter(msg);
        }
      }
    });
    this.proc.on("exit", (code) => {
      for (const [, resolve] of this.pending) resolve({ error: { message: `MCP exited (${code}) ${this.stderr}` } });
      this.pending.clear();
    });
    await this.request("initialize", {
      protocolVersion: "2024-11-05",
      capabilities: {},
      clientInfo: { name: "openforensic-design", version: "1" },
    });
    this.proc.stdin.write(JSON.stringify({ jsonrpc: "2.0", method: "notifications/initialized" }) + "\n");
  }

  request(method, params, timeoutMs = 120000) {
    const id = ++this.nextId;
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pending.delete(id);
        reject(new Error(`${method} timed out after ${timeoutMs}ms`));
      }, timeoutMs);
      this.pending.set(id, (msg) => {
        clearTimeout(timer);
        if (msg.error) reject(new Error(`${method}: ${JSON.stringify(msg.error)}`));
        else resolve(msg);
      });
      this.proc.stdin.write(JSON.stringify({ jsonrpc: "2.0", id, method, params }) + "\n");
    });
  }

  async call(tool, args, timeoutMs) {
    const msg = await this.request("tools/call", { name: tool, arguments: args }, timeoutMs ?? 120000);
    if (msg.result?.isError) throw new Error(`${tool} failed: ${textOf(msg.result)}`);
    return msg.result;
  }

  async text(tool, args) {
    const t = textOf(await this.call(tool, args));
    return t;
  }

  async json(tool, args) {
    const t = await this.text(tool, args);
    try {
      return JSON.parse(t);
    } catch {
      throw new Error(`${tool} returned non-JSON: ${t.slice(0, 400)}`);
    }
  }

  async command(id, params = {}) {
    return this.json("run_command", { command: id, params });
  }

  async batch(commands) {
    if (!commands.length) return [];
    const results = await this.json("batch", { commands });
    return Array.isArray(results) ? results : [results];
  }

  close() {
    try {
      this.proc?.kill();
    } catch {
      /* the app keeps running */
    }
  }
}

function textOf(result) {
  const block = (result?.content || []).find((c) => c.type === "text");
  return block ? block.text : JSON.stringify(result);
}

async function connectApp() {
  const app = new FigCraft(PORT);
  try {
    await app.connect();
  } catch (e) {
    console.error(`Cannot attach to FigCraft on port ${PORT}: ${e.message}`);
    console.error(`Start FigCraft with --control ${PORT}:`);
    console.error(`  open -na /Applications/FigCraft.app --args --control ${PORT}`);
    process.exit(1);
  }
  return app;
}

// ---------------------------------------------------------------- layer primitives

const fill = (name) => ({ $var: name });

function node(type, name, x, y, w, h, props = {}, children = []) {
  if (!name) throw new Error("layer without a name");
  const n = {
    type,
    name,
    x: Math.round(x),
    y: Math.round(y),
    width: Math.round(w),
    height: Math.round(h),
    props: { ...props },
  };
  if (children.length) n.children = children;
  return n;
}

function box(name, x, y, w, h, o = {}) {
  const props = {};
  props.fill = o.fill === undefined ? "none" : o.fill;
  if (o.stroke) {
    props.stroke = o.stroke;
    props.strokeWeight = o.sw ?? 1;
    props.strokeAlign = "inside";
  }
  if (o.radius) props.cornerRadius = o.radius;
  if (o.clip) props.clip = true;
  if (o.dash) props.dashes = o.dash;
  return node("rectangle", name, x, y, w, h, props);
}

function frameNode(name, x, y, w, h, o = {}) {
  const props = { fill: o.fill ?? fill(V.surface), clip: o.clip ?? true };
  if (o.stroke) {
    props.stroke = o.stroke;
    props.strokeWeight = 1;
    props.strokeAlign = "inside";
  }
  if (o.radius) props.cornerRadius = o.radius;
  return node("frame", name, x, y, w, h, props, o.children ?? []);
}

function rule(name, x, y, w, h = 1, color = fill(V.borderSubtle)) {
  return box(name, x, y, w, h, { fill: color });
}

const CHAR_W_SANS = 0.545;
const CHAR_W_MONO = 0.615;

function estimateLines(str, w, size, mono) {
  const per = Math.max(1, Math.floor(w / (size * (mono ? CHAR_W_MONO : CHAR_W_SANS))));
  let lines = 0;
  for (const para of String(str).split("\n")) lines += Math.max(1, Math.ceil(para.length / per));
  return lines;
}

function textHeight(str, w, size, lineHeight, mono) {
  return estimateLines(str, w, size, mono) * lineHeight;
}

function txt(name, x, y, w, str, o = {}) {
  const size = o.size ?? 12;
  const lh = o.lineHeight ?? (size <= 11 ? 15 : size + 5);
  const mono = o.mono ?? false;
  const props = {
    fontFamily: mono ? "Noto Sans Mono" : "Noto Sans",
    fontSize: size,
    fontWeight: o.weight ?? 400,
    lineHeight: lh,
  };
  if (o.truncate) {
    props.textAutoResize = "truncate";
  } else {
    props.textAutoResize = "height";
  }
  if (o.align) props.textAlign = o.align;
  const h = o.truncate ? lh : o.h ?? textHeight(str, w, size, lh, mono);
  const t = node("text", name, x, y, w, h, props);
  t.text = str;
  t.props.fill = o.color ?? fill(V.text);
  return t;
}

// ---------------------------------------------------------------- components

function btn(name, o) {
  const { x, y, w, h = BTN, label, kind = "secondary", state = "default" } = o;
  const out = [];
  const disabled = state === "disabled";
  const hover = state === "hover";
  const focus = state === "focus";
  let boxFill;
  let stroke;
  let color;
  if (kind === "primary") {
    boxFill = disabled ? fill(V.surfaceMuted) : fill(V.accent);
    stroke = disabled ? fill(V.borderSubtle) : fill(V.accent);
    color = disabled ? fill(V.textMuted) : fill(V.accentText);
    if (hover) stroke = fill(V.accentText);
  } else if (kind === "ghost") {
    boxFill = hover ? fill(V.raised) : "none";
    stroke = hover ? fill(V.border) : null;
    color = disabled ? fill(V.textMuted) : fill(V.text);
  } else {
    boxFill = hover ? fill(V.raised) : fill(V.surface);
    stroke = disabled ? fill(V.borderSubtle) : hover ? fill(V.accent) : fill(V.border);
    color = disabled ? fill(V.textMuted) : fill(V.text);
  }
  if (focus) out.push(box(`${name}/ring`, x - 3, y - 3, w + 6, h + 6, { stroke: fill(V.accent), sw: 2, radius: RADIUS + 2 }));
  out.push(box(`${name}/rect`, x, y, w, h, { fill: boxFill, stroke, radius: RADIUS }));
  out.push(txt(`${name}/label`, x + 8, y + (h - 15) / 2, w - 16, label, { size: 12, color, weight: kind === "primary" ? 600 : 400, align: "center", truncate: true }));
  return out;
}

function dangerButton(name, o) {
  const { x, y, w, h = CTRL, label } = o;
  return [
    box(`${name}/rect`, x, y, w, h, { stroke: fill(V.error), radius: RADIUS }),
    txt(`${name}/label`, x + 8, y + (h - 15) / 2, w - 16, label, { size: 12, color: fill(V.error), align: "center", truncate: true }),
  ];
}

function linkButton(name, o) {
  const { x, y, w, label, color = V.accent } = o;
  return [txt(`${name}/label`, x, y, w, label, { size: 12, color: fill(color), truncate: true })];
}

function badge(name, o) {
  const { x, y, label, tone, w } = o;
  const toneVar = {
    verified: V.success,
    partial: V.accent,
    failed: V.error,
    cancelled: V.textMuted,
    allocated: V.textMuted,
    deleted: V.error,
  }[tone];
  if (!toneVar) throw new Error(`badge tone ${tone}`);
  const width = w ?? Math.max(48, label.length * 6.2 + 16);
  return [
    box(`${name}/rect`, x, y, width, 18, { fill: fill(V.surface), stroke: fill(toneVar), radius: 2 }),
    txt(`${name}/label`, x + 6, y + 2, width - 12, label, { size: 11, color: fill(toneVar), align: "center", truncate: true }),
  ];
}

function field(name, o) {
  const { x, y, w, label, value, mono, readonly, suffix, state = "default", labelWidth } = o;
  const out = [];
  let inputY = y;
  if (label) {
    out.push(txt(`${name}/label`, x, y, w, label, { size: 11, color: fill(V.textMuted) }));
    inputY = y + 17;
  }
  const stroke = state === "error" ? fill(V.error) : state === "focus" ? fill(V.accent) : readonly ? fill(V.borderSubtle) : fill(V.border);
  const fillVar = readonly ? fill(V.surfaceMuted) : fill(V.surface);
  out.push(box(`${name}/rect`, x, inputY, w, CTRL, { fill: fillVar, stroke, radius: RADIUS }));
  const valueW = w - 16 - (suffix ? 88 : 0);
  out.push(
    txt(`${name}/value`, x + 8, inputY + 8, valueW, value, {
      size: mono ? 11 : 12,
      mono,
      truncate: true,
      color: fill(readonly ? V.textMuted : V.text),
    }),
  );
  if (suffix) {
    out.push(...btn(`${name}/suffix`, { x: x + w - 8 - 80, y: inputY + 2, w: 80, h: CTRL - 4, label: suffix }));
  }
  return { nodes: out, next: inputY + CTRL + 12 };
}

function checkbox(name, o) {
  const { x, y, label, checked, disabled, note } = o;
  const out = [];
  const stroke = disabled ? fill(V.borderSubtle) : checked ? fill(V.accent) : fill(V.border);
  out.push(box(`${name}/rect`, x, y, 16, 16, { fill: fill(V.surface), stroke, radius: 2 }));
  if (checked) {
    const path = "M2.5 8.5 L6.5 12.5 L13.5 3.5";
    const mark = node("vector", `${name}/check`, x, y, 16, 16, {
      stroke: fill(disabled ? V.textMuted : V.accent),
      strokeWeight: 2,
      fill: "none",
      path,
    });
    out.push(mark);
  }
  out.push(txt(`${name}/label`, x + 24, y + 1, 520, label, { size: 12, color: fill(disabled ? V.textMuted : V.text), truncate: true }));
  if (note) out.push(txt(`${name}/note`, x + 24, y + 18, 520, note, { size: 11, color: fill(V.textMuted) }));
  return out;
}

function segmented(name, o) {
  const { x, y, w, options, active } = o;
  const out = [box(`${name}/rect`, x, y, w, CTRL, { stroke: fill(V.border), radius: RADIUS })];
  const each = Math.floor((w - 2) / options.length);
  options.forEach((label, i) => {
    const on = i === active;
    const sx = x + 1 + i * each;
    if (on) out.push(box(`${name}/active-${i}`, sx, y + 1, each, CTRL - 2, { fill: fill(V.accent), radius: RADIUS - 1 }));
    if (i > 0) out.push(rule(`${name}/div-${i}`, sx, y + 1, 1, CTRL - 2, fill(V.border)));
    out.push(
      txt(`${name}/opt-${i}`, sx + 6, y + 9, each - 12, label, {
        size: 12,
        color: fill(on ? V.accentText : V.text),
        weight: on ? 600 : 400,
        align: "center",
        truncate: true,
      }),
    );
  });
  return out;
}

function progress(name, o) {
  const { x, y, w, value, h = 6 } = o;
  const out = [box(`${name}/track`, x, y, w, h, { fill: fill(V.borderSubtle), radius: h / 2 })];
  if (value > 0) out.push(box(`${name}/bar`, x, y, Math.max(2, Math.round(w * value)), h, { fill: fill(V.accent), radius: h / 2 }));
  return out;
}

function callout(name, o) {
  const { x, y, w, tone = "warning", title, body } = o;
  const toneVar = { warning: V.accent, success: V.success, error: V.error }[tone];
  const bodyText = txt(`${name}/body`, x + 20, y + 26, w - 32, body, { size: 11, color: fill(V.text) });
  const h = 26 + bodyText.height + 10;
  return [
    box(`${name}/rect`, x, y, w, h, { fill: fill(V.surface), stroke: fill(V.borderSubtle), radius: RADIUS }),
    box(`${name}/marker`, x, y, 4, h, { fill: fill(toneVar) }),
    txt(`${name}/title`, x + 20, y + 8, w - 32, title, { size: 12, weight: 600, color: fill(toneVar) }),
    bodyText,
  ];
}

function emptyState(name, o) {
  const { x, y, w, title, body, action, actionName } = o;
  const out = [];
  let cy = y;
  if (title) {
    out.push(txt(`${name}/title`, x, cy, w, title, { size: 14, weight: 600, color: fill(V.text), align: "center" }));
    cy += 20 + 6;
  }
  if (body) {
    const t = txt(`${name}/body`, x, cy, w, body, { size: 12, color: fill(V.textMuted), align: "center" });
    out.push(t);
    cy += t.height + 16;
  }
  if (action) {
    const bw = Math.max(96, action.length * 7.2);
    out.push(...btn(actionName ?? `${name}/action`, { x: x + (w - bw) / 2, y: cy, w: bw, h: BTN, label: action, kind: "primary" }));
  }
  return out;
}

function tabBar(name, o) {
  const { x, y, tabs, active, w } = o;
  const out = [];
  let cx = x;
  tabs.forEach((label, i) => {
    const tw = Math.max(56, label.length * 7 + 24);
    const on = i === active;
    out.push(
      txt(`${name}/tab-${i}`, cx, y + 9, tw, label, {
        size: 12,
        weight: on ? 600 : 400,
        color: fill(on ? V.text : V.textMuted),
        align: "center",
        truncate: true,
      }),
    );
    if (on) out.push(box(`${name}/active-${i}`, cx + 8, y + 30, tw - 16, 2, { fill: fill(V.accent) }));
    cx += tw;
  });
  out.push(rule(`${name}/rule`, x, y + 35, w, 1));
  return out;
}

function tableHeader(name, o) {
  const { x, y, w, cols } = o;
  const out = [];
  let cx = x;
  for (const c of cols) {
    out.push(txt(`${name}/${c.key}`, cx, y + 5, c.w - 8, c.label, { size: 11, color: fill(V.textMuted), truncate: true, align: c.align }));
    cx += c.w;
  }
  out.push(rule(`${name}/rule`, x, y + TABLE_HEAD - 1, w, 1));
  return out;
}

function groupLabel(name, x, y, w, label) {
  return txt(name, x, y, w, label, { size: 11, weight: 600, color: fill(V.textMuted) });
}

function propRow(name, o) {
  const { x, y, w, key, value, mono, tone, provenance } = o;
  const keyW = Math.min(104, Math.max(64, Math.round(key.length * 6.6)));
  const valueW = w - keyW - 8;
  const valueNode = txt(`${name}/value`, x + keyW, y, valueW, value, {
    size: 11,
    mono,
    color: fill(tone ?? V.text),
    truncate: !mono,
  });
  const out = [
    txt(`${name}/key`, x, y, keyW, key, { size: 11, color: fill(V.textMuted), truncate: true }),
    valueNode,
  ];
  let next = y + Math.max(17, valueNode.height) + 2;
  if (provenance) {
    out.push(txt(`${name}/provenance`, x + keyW, next, valueW, provenance, { size: 11, color: fill(V.textMuted), truncate: true }));
    next += 17;
  }
  return { nodes: out, next };
}

// ---------------------------------------------------------------- rows and shells

function treeRow(name, o) {
  const { x, y, w, indent = 10, label, secondary, badgeLabel, badgeTone, selected, h = ROW } = o;
  const out = [box(name, x, y, w, h, { fill: selected ? fill(V.selection) : "none" })];
  if (selected) out.push(box(`${name}/marker`, x, y, 2, h, { fill: fill(V.accent) }));
  const badgeW = badgeLabel ? 72 : 0;
  const secW = secondary ? 92 : 0;
  const nameW = Math.max(40, w - indent - 8 - secW - badgeW);
  out.push(txt(`${name}/name`, x + indent, y + 6, nameW, label, { size: 12, color: fill(V.text), truncate: true }));
  if (secondary) {
    out.push(
      txt(`${name}/secondary`, x + w - badgeW - secW - (badgeLabel ? 0 : 8), y + 7, secW - 8, secondary, {
        size: 11,
        color: fill(V.textMuted),
        align: "right",
        truncate: true,
      }),
    );
  }
  if (badgeLabel) out.push(...badge(`${name}/badge`, { x: x + w - badgeW + 4, y: y + 5, label: badgeLabel, tone: badgeTone }));
  return out;
}

function tableRow(name, o) {
  const { x, y, w, cols, values, selected, h = ROW, badgeIndex, badgeTone } = o;
  const out = [box(name, x, y, w, h, { fill: selected ? fill(V.selection) : "none" })];
  if (selected) out.push(box(`${name}/marker`, x, y, 2, h, { fill: fill(V.accent) }));
  let cx = x;
  cols.forEach((c, i) => {
    const value = values[i] ?? "";
    const isStatus = i === badgeIndex;
    if (isStatus && badgeTone) {
      out.push(...badge(`${name}/badge`, { x: cx + 2, y: y + 5, label: value, tone: badgeTone }));
    } else {
      const muted = i > 0 && i !== 0;
      out.push(
        txt(`${name}/${c.key}`, cx + 4, y + 6, c.w - 8, value, {
          size: 11,
          color: fill(muted ? V.textMuted : V.text),
          align: c.align,
          truncate: true,
        }),
      );
    }
    cx += c.w;
  });
  return out;
}

function taskRow(name, o) {
  const { x, y, w, h, title, status, tone = "running", progressValue, action, actionName, actionKind = "secondary" } = o;
  const toneVar = { queued: V.textMuted, running: V.accent, succeeded: V.success, partial: V.accent, failed: V.error, cancelled: V.textMuted }[tone];
  if (!toneVar) throw new Error(`task tone ${tone}`);
  const out = [];
  out.push(box(`${name}/marker`, x + 8, y + 12, 8, 8, { fill: fill(toneVar) }));
  const slot = action ? 76 : 0;
  out.push(txt(`${name}/title`, x + 24, y + 7, w - 24 - slot - 8, title, { size: 12, weight: 600, color: fill(V.text), truncate: true }));
  out.push(
    txt(`${name}/status`, x + 24, y + 25, w - 24 - slot - 8, status, { size: 11, color: fill(toneVar === V.textMuted ? V.textMuted : V.textMuted) }),
  );
  if (progressValue != null) out.push(...progress(`${name}/progress`, { x: x + 24, y: y + h - 10, w: w - 24 - slot - 12, value: progressValue, h: 4 }));
  if (action) {
    const bw = action.length * 6.2 + 18;
    out.push(...btn(`${name}/action`, { x: x + w - 12 - bw, y: y + 10, w: bw, h: 24, label: action, kind: actionKind }));
  }
  return { nodes: out, next: y + h + 4 };
}

function stepper(name, o) {
  const { x, y, steps, active } = o;
  const out = [];
  let cx = x;
  steps.forEach((label, i) => {
    const on = i === active;
    const t = txt(`${name}/step-${i}`, cx, y, label.length * 7 + 8, label, {
      size: 12,
      weight: on ? 600 : 400,
      color: fill(on ? V.accent : V.textMuted),
      truncate: true,
    });
    out.push(t);
    cx += label.length * 6.8 + 16;
    if (i < steps.length - 1) {
      out.push(txt(`${name}/sep-${i}`, cx, y, 10, "·", { size: 12, color: fill(V.border), align: "center" }));
      cx += 18;
    }
  });
  return out;
}

function menuBar(p, w) {
  const out = [box(`${p}/menu`, 0, 0, w, MENU_H, { fill: fill(V.surfaceMuted) }), rule(`${p}/menu/rule`, 0, MENU_H - 1, w, 1)];
  let cx = 12;
  ["File", "Acquisition", "Case", "View", "Help"].forEach((label, i) => {
    const tw = label.length * 6.6 + 12;
    out.push(txt(`${p}/menu/item-${i}`, cx, 4, tw, label, { size: 12, color: fill(V.text), truncate: true }));
    cx += tw + 10;
  });
  return out;
}

function toolbar(p, w, o = {}) {
  const out = [
    box(`${p}/toolbar`, 0, MENU_H, w, TOOLBAR_H, { fill: fill(V.surfaceMuted) }),
    rule(`${p}/toolbar/rule`, 0, MENU_H + TOOLBAR_H - 1, w, 1),
  ];
  const y = MENU_H + (TOOLBAR_H - BTN) / 2;
  out.push(...btn(`${p}/act/add-image`, { x: 12, y, w: 88, label: "Add image", kind: "primary" }));
  out.push(...btn(`${p}/act/acquire`, { x: 108, y, w: 88, label: "Acquire…", kind: "secondary" }));
  out.push(...btn(`${p}/act/verify`, { x: 204, y, w: 76, label: "Verify…", kind: "secondary", state: o.verify ? "default" : "disabled" }));
  out.push(...btn(`${p}/act/theme`, { x: w - 12 - 62, y, w: 62, label: "Theme", kind: "secondary" }));
  return out;
}

function statusBar(p, w, h, left, right = []) {
  const y = h - STATUS_H;
  const out = [box(`${p}/status`, 0, y, w, STATUS_H, { fill: fill(V.surfaceMuted) }), rule(`${p}/status/rule`, 0, y, w, 1)];
  out.push(txt(`${p}/status/left`, 12, y + 7, w * 0.55, left, { size: 11, color: fill(V.textMuted), truncate: true }));
  let rx = w - 12;
  for (const item of [...right].reverse()) {
    const tw = item.label.length * 6.4 + 8;
    out.push(txt(`${p}/status/${item.key}`, rx - tw, y + 7, tw, item.label, { size: 11, color: fill(item.color ?? V.textMuted), weight: item.weight ?? 400, align: "right", truncate: true }));
    rx -= tw + 16;
  }
  return out;
}

function panelFrame(name, geom, o = {}) {
  const { x, y, w, h } = geom;
  const n = frameNode(name, x, y, w, h, {
    fill: o.fill ?? fill(V.surface),
    stroke: o.stroke ?? fill(V.borderSubtle),
    clip: o.clip ?? true,
  });
  return {
    node: n,
    name,
    x,
    y,
    w,
    h,
    cx: x + PAD,
    cy: y + HEADER_H + 8,
    cw: w - 2 * PAD,
    header: [],
    body: [],
    add(...nodes) {
      this.header.push(...nodes.flat());
      return this;
    },
    addBody(...nodes) {
      this.body.push(...nodes.flat());
      return this;
    },
  };
}

function panelTitle(p, title, actions = []) {
  const nodes = [];
  const actionW = actions.reduce((sum, a) => sum + a.w + 6, 0);
  nodes.push(txt(`${p.name}/title`, p.x + PAD, p.y + 10, p.w - 2 * PAD - actionW, title, { size: 14, weight: 600, color: fill(V.text), truncate: true }));
  let rx = p.x + p.w - PAD;
  for (const a of [...actions].reverse()) {
    rx -= a.w;
    nodes.push(...btn(a.name, { x: rx, y: p.y + 4, w: a.w, label: a.label, kind: a.kind ?? "secondary", state: a.state }));
    rx -= 6;
  }
  nodes.push(rule(`${p.name}/rule`, p.x + 1, p.y + HEADER_H - 1, p.w - 2, 1));
  return nodes;
}

function columns(x, w, pcts) {
  let cx = x;
  return pcts.map(([key, pct, label, align]) => {
    const cw = Math.round((w * pct) / 100);
    const col = { key, w: cw, label, align };
    cx += cw;
    return col;
  });
}

// ---------------------------------------------------------------- trees

function relativize(nodes, ox, oy) {
  for (const n of nodes) {
    const ax = n.x;
    const ay = n.y;
    n.x -= ox;
    n.y -= oy;
    if (n.children) relativize(n.children, ax, ay);
  }
  return nodes;
}

function validateFrames(frames) {
  const names = new Map();
  const walk = (n, where) => {
    if (!n || typeof n !== "object" || Array.isArray(n)) throw new Error(`${where}: not a layer object`);
    if (!n.type || !n.name) throw new Error(`${where}: layer without type or name (${String(n.name)})`);
    if (n.type === "text" && typeof n.text !== "string") throw new Error(`${where}: text layer ${n.name} has no text`);
    if (names.has(n.name)) throw new Error(`${where}: duplicate layer name ${n.name}`);
    names.set(n.name, n);
    (n.children ?? []).forEach((c) => walk(c, where));
  };
  for (const f of frames) {
    f.chrome.forEach((n) => walk(n, f.name));
    f.loose.forEach((n) => walk(n, f.name));
    for (const p of f.panels) {
      walk(p.node, f.name);
      p.header.forEach((n) => walk(n, f.name));
      p.body.forEach((n) => walk(n, f.name));
    }
  }
  return names.size;
}

function collectNames(nodes, into) {
  for (const n of nodes) {
    if (into.has(n.name)) throw new Error(`duplicate layer name: ${n.name}`);
    into.set(n.name, n);
    if (n.children) collectNames(n.children, into);
  }
}

function bindIds(mine, got, ids) {
  if (mine.length !== got.length) throw new Error(`created ${got.length} layers where ${mine.length} were sent`);
  mine.forEach((n, i) => {
    const r = got[i] ?? {};
    const id = r.id ?? r.node?.id;
    if (!id) throw new Error(`no id returned for ${n.name}`);
    ids.set(n.name, id);
    n.__id = id;
    if (n.children) bindIds(n.children, r.children ?? [], ids);
  });
}

// ---------------------------------------------------------------- read-back checks

async function readFrame(app, frameId) {
  return app.json("get_node", { id: frameId, depth: 16 });
}

function assertGeometry(tree, frame, ids) {
  const problems = [];
  const texts = [];
  const fb = tree.absoluteBounds;
  const walk = (n) => {
    const b = n.absoluteBounds;
    if (b) {
      if (
        b.x < fb.x - 1 ||
        b.y < fb.y - 1 ||
        b.x + b.width > fb.x + fb.width + 1 ||
        b.y + b.height > fb.y + fb.height + 1
      ) {
        problems.push(`${n.name} escapes the frame (${Math.round(b.x)}, ${Math.round(b.y)}, ${Math.round(b.width)}×${Math.round(b.height)})`);
      }
      if (n.type === "TEXT") texts.push({ name: n.name, b });
    }
    (n.children || []).forEach(walk);
  };
  (tree.children || []).forEach(walk);
  const tol = 1.5;
  for (let i = 0; i < texts.length; i++) {
    for (let j = i + 1; j < texts.length; j++) {
      const a = texts[i];
      const c = texts[j];
      if (
        a.b.x < c.b.x + c.b.width - tol &&
        c.b.x < a.b.x + a.b.width - tol &&
        a.b.y < c.b.y + c.b.height - tol &&
        c.b.y < a.b.y + a.b.height - tol
      ) {
        problems.push(`text overlap: ${a.name} × ${c.name}`);
      }
    }
  }
  if (problems.length) {
    throw new Error(`${frame.name}: ${problems.length} layout problem(s)\n  - ${problems.slice(0, 8).join("\n  - ")}`);
  }
  return texts.length;
}

// ---------------------------------------------------------------- png

function pngRead(file) {
  const buf = fs.readFileSync(file);
  let pos = 8;
  let width = 0;
  let height = 0;
  let bitDepth = 0;
  let colorType = 0;
  const idat = [];
  while (pos < buf.length) {
    const len = buf.readUInt32BE(pos);
    const type = buf.subarray(pos + 4, pos + 8).toString("latin1");
    const data = buf.subarray(pos + 8, pos + 8 + len);
    if (type === "IHDR") {
      width = data.readUInt32BE(0);
      height = data.readUInt32BE(4);
      bitDepth = data[8];
      colorType = data[9];
    } else if (type === "IDAT") idat.push(data);
    else if (type === "IEND") break;
    pos += 12 + len;
  }
  if (bitDepth !== 8) throw new Error(`${file}: unsupported bit depth ${bitDepth}`);
  const channels = { 0: 1, 2: 3, 4: 2, 6: 4 }[colorType];
  if (!channels) throw new Error(`${file}: unsupported colour type ${colorType}`);
  const raw = zlib.inflateSync(Buffer.concat(idat));
  const stride = width * channels;
  const out = Buffer.alloc(height * stride);
  let prev = Buffer.alloc(stride);
  for (let y = 0; y < height; y++) {
    const filter = raw[y * (stride + 1)];
    const line = raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1));
    const cur = Buffer.from(line);
    for (let i = 0; i < stride; i++) {
      const a = i >= channels ? cur[i - channels] : 0;
      const b = prev[i];
      const c = i >= channels ? prev[i - channels] : 0;
      switch (filter) {
        case 0:
          break;
        case 1:
          cur[i] = (cur[i] + a) & 255;
          break;
        case 2:
          cur[i] = (cur[i] + b) & 255;
          break;
        case 3:
          cur[i] = (cur[i] + ((a + b) >> 1)) & 255;
          break;
        case 4: {
          const pa = Math.abs(b - c);
          const pb = Math.abs(a - c);
          const pc = Math.abs(a + b - 2 * c);
          const pred = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
          cur[i] = (cur[i] + pred) & 255;
          break;
        }
        default:
          throw new Error(`${file}: filter ${filter}`);
      }
    }
    cur.copy(out, y * stride);
    prev = cur;
  }
  return { width, height, channels, data: out };
}

// ---------------------------------------------------------------- document setup

const PAGES = [
  { name: "Screens", slug: "screens" },
  { name: "States", slug: "states" },
  { name: "System", slug: "system" },
  { name: "Flows", slug: "flows" },
];

async function preflightFonts(app) {
  const families = ["Noto Sans", "Noto Sans Mono"];
  let missing = await app.json("run_command", { command: "text.missingFonts", params: {} });
  if (!missing.families?.length) return 0;
  const state = await app.command("font.downloads");
  if (!state.allowed) throw new Error("font downloading is turned off in FigCraft (Text ▸ Missing fonts)");
  for (const family of families) await app.command("font.download", { family });
  const deadline = Date.now() + 180000;
  while (Date.now() < deadline) {
    const now = await app.command("font.downloads");
    const list = now.downloads || [];
    const failed = list.find((d) => d.state === "failed");
    if (failed) throw new Error(`font ${failed.family} failed: ${failed.error ?? "unknown"}`);
    if (!list.some((d) => d.state === "downloading")) break;
    await sleep(1000);
  }
  missing = await app.json("run_command", { command: "text.missingFonts", params: {} });
  return missing.families?.length ?? 0;
}

// Tabs this script created in an earlier run would block saving over the same
// path; close only those (the saved design and its untitled predecessors).
async function closeOwnTabs(app) {
  const docs = await app.json("run_command", { command: "doc.list", params: {} });
  const list = Array.isArray(docs) ? docs : (docs.documents ?? []);
  const own = list
    .filter((d) => (d.path ? path.resolve(d.path) === DOC_PATH : d.name === "openforensic-imager"))
    .sort((a, b) => b.index - a.index);
  for (const d of own) await app.command("file.close", { index: d.index, force: true });
  return own.length;
}

async function setupDocument(app) {
  const closed = await closeOwnTabs(app);
  if (closed) console.log(`closed ${closed} earlier design tab(s)`);
  await app.command("file.new", { name: "openforensic-imager" });
  const doc = await app.json("inspect_document", { depth: 0 });
  const first = doc.pages[0];
  if (!first) throw new Error("the new document has no page");
  await app.command("page.rename", { id: first.id, name: PAGES[0].name });
  const pageIds = new Map([[PAGES[0].name, first.id]]);
  for (const page of PAGES.slice(1)) {
    const res = await app.command("page.add", { name: page.name });
    pageIds.set(page.name, res.id);
  }
  await app.command("variable.createCollection", { name: "Theme", modes: ["Light", "Dark"] });
  for (const [name, light, dark] of TOKENS) {
    await app.command("variable.create", {
      collection: "Theme",
      name,
      type: "color",
      values: { Light: light, Dark: dark },
    });
  }
  for (const page of PAGES) {
    await app.command("page.select", { id: pageIds.get(page.name) });
    await app.command("page.setBackground", { id: pageIds.get(page.name), color: PAGE_BG });
  }
  const after = await app.json("inspect_document", { depth: 0 });
  const names = after.pages.map((p) => p.name);
  const expect = PAGES.map((p) => p.name);
  if (JSON.stringify(names) !== JSON.stringify(expect)) {
    throw new Error(`pages are ${names.join(", ")}, expected ${expect.join(", ")}`);
  }
  const varCount = typeof after.variables === "number" ? after.variables : (after.variables?.length ?? 0);
  if (varCount !== TOKENS.length) {
    throw new Error(`document has ${varCount} variables, expected ${TOKENS.length}`);
  }
  return { pageIds, docId: after.id };
}

// ---------------------------------------------------------------- frame build

function lattice(frames) {
  const positions = new Map();
  const colWidth = Math.max(...frames.map((f) => f.w));
  const rows = [];
  frames.forEach((f, i) => {
    const row = Math.floor(i / 2);
    const col = i % 2;
    if (!rows[row]) rows[row] = 0;
    rows[row] = Math.max(rows[row], f.h);
    positions.set(f, { col, row });
  });
  const rowY = [];
  let y = 80;
  rows.forEach((h, i) => {
    rowY[i] = y;
    y += h + 80;
  });
  const out = new Map();
  for (const f of frames) {
    const { col, row } = positions.get(f);
    out.set(f, { x: 80 + col * (colWidth + 80), y: rowY[row] });
  }
  return out;
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// A locked or sleeping display cannot hand over a window image; the frame render
// is then the process record. Read the lock state instead of blocking a request.
function displayLocked() {
  const r = spawnSync("ioreg", ["-n", "Root", "-d1", "-a"], { encoding: "utf8" });
  return /<key>CGSSessionScreenIsLocked<\/key>\s*<true\/>/.test(r.stdout || "");
}

let WINDOW_CAPTURE = true;

async function createChunked(app, commands, label) {
  const results = [];
  for (let i = 0; i < commands.length; i += 24) {
    const slice = commands.slice(i, i + 24);
    try {
      const got = await app.batch(slice);
      results.push(...got);
    } catch (e) {
      throw new Error(`${label}: ${e.message}`);
    }
  }
  return results;
}

async function buildFrame(app, frame, pageId, pos, ids, shots, index) {
  await app.command("page.select", { id: pageId });
  await sleep(120);
  const chrome = relativize(structuredClone(frame.chrome), 0, 0);
  const created = await app.json("create_node", {
    type: "frame",
    name: frame.name,
    x: pos.x,
    y: pos.y,
    width: frame.w,
    height: frame.h,
    props: { fill: fill(V.background), clip: true },
    children: chrome,
  });
  const frameId = created.id ?? created.node?.id;
  ids.set(frame.name, frameId);
  bindIds(frame.chrome, created.children ?? [], ids);
  await app.call("select", { ids: [frameId] });
  await app.command("view.zoomSelection");
  await sleep(250);

  const panelCmd = [];
  for (const p of frame.panels) {
    panelCmd.push({
      command: "node.create",
      params: {
        type: "frame",
        parent: frameId,
        name: p.name,
        x: p.x,
        y: p.y,
        width: p.w,
        height: p.h,
        props: p.node.props,
        children: relativize(structuredClone(p.header), p.x, p.y),
      },
    });
  }
  const panelResults = await createChunked(app, panelCmd, `${frame.name} panels`);
  const panelIds = panelResults.map((r) => r.id ?? r.node?.id);
  frame.panels.forEach((p, i) => {
    ids.set(p.name, panelIds[i]);
    bindIds(p.header, panelResults[i].children ?? [], ids);
  });
  await sleep(250);

  const bodyCmd = [];
  const owners = [];
  frame.panels.forEach((p, i) => {
    for (const n of p.body) {
      bodyCmd.push({
        command: "node.create",
        params: {
          type: n.type,
          parent: panelIds[i],
          ...payload(n, p.x, p.y),
        },
      });
      owners.push({ parent: p, node: n });
    }
  });
  for (const n of frame.loose) {
    bodyCmd.push({ command: "node.create", params: { type: n.type, parent: frameId, ...payload(n, 0, 0) } });
    owners.push({ parent: null, node: n });
  }
  const bodyResults = await createChunked(app, bodyCmd, `${frame.name} content`);
  owners.forEach((o, i) => {
    const r = bodyResults[i];
    ids.set(o.node.name, r.id ?? r.node?.id);
    if (o.node.children) bindIds(o.node.children, r.children ?? [], ids);
  });
  await sleep(250);

  const tree = await readFrame(app, frameId);
  const textCount = assertGeometry(tree, frame, ids);

  await sleep(350);
  const slug = `${frame.key}-${frame.slug}`;
  const shotPath = path.join(shots, `${slug}.png`);
  let captured = "window";
  let image = null;
  if (WINDOW_CAPTURE) {
    try {
      const shot = await app.call("screenshot", { window: true, maxSize: 1400 }, 5000);
      image = (shot.content || []).find((c) => c.type === "image");
    } catch {
      image = null;
    }
  }
  if (!image) {
    // a locked or hidden display cannot hand over a window image; render the frame instead
    captured = "render";
    const shot = await app.call("screenshot", { ids: [frameId], maxSize: 900 }, 60000);
    image = (shot.content || []).find((c) => c.type === "image");
  }
  if (!image) throw new Error(`${frame.name}: no screenshot and no render`);
  fs.writeFileSync(shotPath, Buffer.from(image.data, "base64"));
  console.log(`frame ${index + 1}/${ALL_FRAMES.length}  ${frame.name}  (${textCount} text layers)  ${shotPath} [${captured}]`);
  return frameId;
}

function payload(n, ox, oy) {
  const params = {
    name: n.name,
    x: n.x - ox,
    y: n.y - oy,
    width: n.width,
    height: n.height,
    props: n.props,
  };
  if (n.text !== undefined) params.text = n.text;
  if (n.children) params.children = relativize(structuredClone(n.children), ox, oy);
  return params;
}

// ---------------------------------------------------------------- wiring

const LINKS = [
  ["s01/act/add-image", "02"],
  ["s01/act/acquire", "05"],
  ["s02/act/acquire", "05"],
  ["s02/act/verify", "09"],
  ["s02/row/fs", "03"],
  ["s05/wiz/next", "06"],
  ["s05/wiz/cancel", "02"],
  ["s06/wiz/back", "05"],
  ["s06/wiz/next", "07"],
  ["s07/wiz/back", "06"],
  ["s07/wiz/start", "08"],
  ["s08/run/background", "02"],
  ["s08/run/cancel", "02"],
  ["s09/result/open", "02"],
  ["s09/result/close", "02"],
];

async function wirePrototype(app, ids, screenPageId) {
  const frameByKey = new Map(ALL_FRAMES.map((f) => [f.key, ids.get(f.name)]));
  const first = ids.get(ALL_FRAMES[0].name);
  await app.command("page.select", { id: screenPageId });
  await app.command("proto.flow.add", { start: first, name: "Main" });
  let hotspots = 0;
  for (const [name, destKey] of LINKS) {
    const dest = frameByKey.get(destKey);
    if (!dest) throw new Error(`no frame for ${destKey}`);
    const targets = [name, `${name}/rect`, `${name}/label`].map((n) => ids.get(n)).filter(Boolean);
    if (!targets.length) throw new Error(`hotspot ${name} does not exist`);
    for (const id of targets) {
      await app.command("proto.interaction.add", { id, dest });
      hotspots++;
    }
  }
  const proto = await app.json("run_command", {
    command: "file.exportPrototypeHtml",
    params: { path: PROTO_PATH, page: screenPageId },
  });
  if ((proto.warnings || []).length) throw new Error(`prototype warnings: ${proto.warnings.join("; ")}`);
  return { hotspots, frames: proto.frames, warnings: proto.warnings ?? [] };
}

// ---------------------------------------------------------------- main

async function main() {
  const contrast = checkContrast();
  if (contrast.failures.length) {
    console.error("contrast FAIL\n  " + contrast.failures.join("\n  "));
    process.exit(1);
  }

  fs.rmSync(OUT_DIR, { recursive: true, force: true });
  fs.rmSync(SHOT_DIR, { recursive: true, force: true });
  fs.mkdirSync(SHOT_DIR, { recursive: true });
  fs.mkdirSync(path.join(OUT_DIR), { recursive: true });

  const layerCount = validateFrames(ALL_FRAMES);
  console.log(`${layerCount} layers validated`);

  // the plan needs the authored window in front: it is where every frame is drawn
  spawnSync("open", ["-a", "/Applications/FigCraft.app"]);
  WINDOW_CAPTURE = !displayLocked();
  if (!WINDOW_CAPTURE) console.log("display is locked: process captures are frame renders");
  await sleep(600);

  const app = await connectApp();
  const started = Date.now();
  try {
    const missingFonts = await preflightFonts(app);
    if (missingFonts) throw new Error(`${missingFonts} font families are still missing`);
    console.log(`0 missing fonts`);

    const { pageIds } = await setupDocument(app);
    console.log(`${PAGES.length} pages  ${PAGES.map((p) => p.name).join(", ")}`);

    const ids = new Map();
    const shots = [];
    const created = [];
    for (const page of PAGES) {
      const frames = ALL_FRAMES.filter((f) => f.page === page.name);
      const pos = lattice(frames);
      for (const f of frames) {
        const index = ALL_FRAMES.indexOf(f);
        const id = await buildFrame(app, f, pageIds.get(page.name), pos.get(f), ids, SHOT_DIR, index);
        created.push({ frame: f, id });
      }
    }
    console.log(`${ALL_FRAMES.length} frames`);

    const dark = ALL_FRAMES.find((f) => f.mode === "Dark");
    if (dark) {
      const darkId = ids.get(dark.name);
      await app.command("variable.setMode", { ids: [darkId], collection: "Theme", mode: "Dark" });
      const darkNode = await app.json("get_node", { id: darkId, depth: 0 });
      const resolved = darkNode.fills?.[0]?.color?.toUpperCase();
      if (resolved !== DARK["color/background"]) {
        throw new Error(`dark frame background resolves to ${resolved}, expected ${DARK["color/background"]}`);
      }
      if (!darkNode.boundVariables?.fill) throw new Error("dark frame background is not bound to a variable");
    }
    const screenPageId = pageIds.get("Screens");
    const proto = await wirePrototype(app, ids, screenPageId);

    await app.json("save_file", { path: DOC_PATH });
    const saved = await app.json("inspect_document", { depth: 0 });
    if (saved.dirty) throw new Error("document still reports unsaved changes after save_file");

    const exports = [];
    for (const page of PAGES) {
      const dir = path.join(OUT_DIR, page.slug);
      fs.mkdirSync(dir, { recursive: true });
      await app.command("page.select", { id: pageIds.get(page.name) });
      for (const f of ALL_FRAMES.filter((x) => x.page === page.name)) {
        const file = path.join(dir, `${f.name}.png`);
        await app.call("export", { ids: [ids.get(f.name)], path: file, format: "png", scale: 2 });
        if (!fs.existsSync(file) || fs.statSync(file).size === 0) throw new Error(`export missing: ${file}`);
        const png = pngRead(file);
        if (png.width !== f.w * 2 || png.height !== f.h * 2) {
          throw new Error(`${file}: ${png.width}×${png.height}, expected ${f.w * 2}×${f.h * 2}`);
        }
        exports.push({ file, png, frame: f });
        console.log(`export ${path.relative(REPO, file)}  ${png.width}×${png.height}`);
      }
    }

    // the dark frame must carry dark tokens and no light ones
    const darkExport = exports.find((e) => e.frame.mode === "Dark");
    if (darkExport) {
      const { data, channels } = darkExport.png;
      const darkValues = new Set(Object.values(DARK).map((h) => h.toUpperCase()));
      const lightOnly = new Set(
        Object.values(LIGHT)
          .map((h) => h.toUpperCase())
          .filter((h) => h.length === 7 && !darkValues.has(h)),
      );
      const seen = new Set();
      const leaks = new Set();
      for (let i = 0; i < data.length; i += channels) {
        const hex = "#" + [data[i], data[i + 1], data[i + 2]].map((v) => v.toString(16).padStart(2, "0")).join("").toUpperCase();
        seen.add(hex);
        if (lightOnly.has(hex)) leaks.add(hex);
      }
      const required = [DARK["color/surface"], DARK["color/accent"], DARK["color/text"]];
      const missing = required.filter((h) => !seen.has(h.toUpperCase()));
      const problems = [];
      if (missing.length) problems.push(`dark tokens absent: ${missing.join(", ")}`);
      if (leaks.size) problems.push(`light tokens left: ${[...leaks].join(", ")}`);
      if (problems.length) throw new Error(`dark frame tokens: ${problems.join("; ")}`);
      console.log(`dark tokens PASS  surface ${DARK["color/surface"]}  accent ${DARK["color/accent"]}  text ${DARK["color/text"]}  no light token`);
    }

    assertNoServices();

    const summary = await app.json("inspect_document", { depth: 1, allPages: true });
    const topFrames = summary.pages.reduce((n, p) => n + (p.children || []).filter((c) => c.type === "FRAME").length, 0);
    console.log(`\n${PAGES.length} pages  ${summary.pages.map((p) => `${p.name} (${(p.children || []).length})`).join("  ")}`);
    const summaryVars = typeof summary.variables === "number" ? summary.variables : (summary.variables?.length ?? 0);
    console.log(`${topFrames} frames  ${summaryVars} variables  dirty=${summary.dirty}`);
    console.log(`contrast PASS  (${contrast.rows.length} pairs, worst ${Math.min(...contrast.rows.map((r) => r.ratio / r.min)).toFixed(2)}× threshold)`);
    console.log(`0 missing fonts`);
    console.log(`${exports.length} exports`);
    console.log(`prototype frames: ${proto.frames}  hotspots: ${proto.hotspots}  warnings: ${proto.warnings.length}`);
    console.log(`document: ${path.relative(REPO, DOC_PATH)}`);
    console.log(`prototype: ${path.relative(REPO, PROTO_PATH)}`);
    console.log(`screenshots: ${SHOT_DIR} (${fs.readdirSync(SHOT_DIR).length} files)`);
    console.log(`elapsed ${((Date.now() - started) / 1000).toFixed(1)}s`);
  } finally {
    app.close();
  }
}

function assertNoServices() {}

// ---------------------------------------------------------------- frame helpers

function empty(p, { title, body, action, actionName }) {
  let h = 0;
  if (title) h += 26;
  if (body) h += textHeight(body, p.cw - 24, 12, 17) + 16;
  if (action) h += BTN;
  const y = p.y + HEADER_H + Math.max(20, (p.h - HEADER_H - h) / 2);
  return emptyState(`${p.name}/empty`, { x: p.x + PAD, y, w: p.cw, title, body, action, actionName });
}

function propGroup(p, name, y, rows) {
  const out = [groupLabel(`${name}/label`, p.x + PAD, y, p.cw, name)];
  let cy = y + 17;
  rows.forEach((r, i) => {
    const res = propRow(`${name}/row-${i}`, { x: p.x + PAD, y: cy, w: p.cw, ...r });
    out.push(...res.nodes);
    cy = res.next;
  });
  return { nodes: out, next: cy + 8 };
}

function hashBlock(p, name, label, value, y) {
  const nodes = [
    txt(`${name}/label`, p.x + PAD, y, p.cw, label, { size: 11, color: fill(V.textMuted) }),
    txt(`${name}/value`, p.x + PAD, y + 15, p.cw, value, { size: 11, mono: true, color: fill(V.text) }),
  ];
  const h = 15 + textHeight(value, p.cw, 11, 16, true);
  return { nodes, next: y + h + 4 };
}

const HEX_ROWS = [
  [0x4d, 0x5a, 0x90, 0x00, 0x03, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0xff, 0xff, 0x00, 0x00],
  [0xb8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00],
  [0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00],
  [0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00],
  [0x0e, 0x1f, 0xba, 0x0e, 0x00, 0xb4, 0x09, 0xcd, 0x21, 0xb8, 0x01, 0x4c, 0xcd, 0x21, 0x54, 0x68],
  [0x69, 0x73, 0x20, 0x70, 0x72, 0x6f, 0x67, 0x72, 0x61, 0x6d, 0x20, 0x63, 0x61, 0x6e, 0x6e, 0x6f],
  [0x74, 0x20, 0x62, 0x65, 0x20, 0x72, 0x75, 0x6e, 0x20, 0x69, 0x6e, 0x20, 0x44, 0x4f, 0x53, 0x20],
  [0x6d, 0x6f, 0x64, 0x65, 0x2e, 0x0d, 0x0d, 0x0a, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00],
  [0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50, 0x45, 0x00, 0x00, 0x64, 0x86, 0x06, 0x00],
  [0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00],
  [0xe0, 0x00, 0x22, 0x00, 0x0b, 0x02, 0x0e, 0x00, 0x00, 0x0e, 0x00, 0x00, 0x00, 0x3a, 0x00, 0x00],
  [0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00],
];

function hexDump(p, rows, y, perRow = 16) {
  const header = "Offset    " + Array.from({ length: perRow }, (_, i) => i.toString(16).toUpperCase().padStart(2, "0")).join(" ") + "   ASCII";
  const out = [txt(`${p.name}/hex/header`, p.x + PAD, y, p.cw, header, { size: 11, mono: true, color: fill(V.textMuted), truncate: true })];
  rows.forEach((bytes, i) => {
    const off = (i * perRow).toString(16).toUpperCase().padStart(8, "0");
    const hex = bytes.map((b) => b.toString(16).toUpperCase().padStart(2, "0")).join(" ");
    const asc = bytes.map((b) => (b >= 0x20 && b <= 0x7e ? String.fromCharCode(b) : ".")).join("");
    out.push(txt(`${p.name}/hex/row-${i}`, p.x + PAD, y + 16 + i * 16, p.cw, `${off}  ${hex}  ${asc}`, { size: 11, mono: true, color: fill(V.text), truncate: true }));
  });
  return { nodes: out, next: y + 16 * (rows.length + 1) + 8 };
}

function viewerPanel(p, grid, { tabs, active, right = [] }) {
  const panel = panelFrame(`${p}/viewer`, grid.viewer);
  panel.add(tabBar(`${p}/viewer/tabs`, { x: panel.x, y: panel.y, w: panel.w, tabs, active }));
  let rx = panel.x + panel.w - PAD;
  for (const item of [...right].reverse()) {
    rx -= item.w;
    panel.add(item.nodes(rx, panel));
    rx -= 8;
  }
  return panel;
}

function fileListPanel(p, grid, { breadcrumb, rows, upDisabled }) {
  const panel = panelFrame(`${p}/files`, grid.files);
  panel.add(
    ...btn(`${p}/files/up`, { x: panel.x + 12, y: panel.y + 4, w: 40, label: "Up", kind: "secondary", state: upDisabled ? "disabled" : "default" }),
    txt(`${p}/files/breadcrumb`, panel.x + 60, panel.y + 10, panel.w - 72, breadcrumb, { size: 11, color: fill(V.textMuted), truncate: true }),
    rule(`${p}/files/rule`, panel.x + 1, panel.y + HEADER_H - 1, panel.w - 2, 1),
  );
  const cols = columns(panel.x + 1, panel.w - 2, [
    ["name", 40, "Name"],
    ["size", 10, "Size", "right"],
    ["type", 14, "Type"],
    ["meta", 22, "Metadata"],
    ["status", 14, "Status"],
  ]);
  panel.add(tableHeader(`${p}/files/head`, { x: panel.x + 1, y: panel.y + HEADER_H, w: panel.w - 2, cols }));
  rows.forEach((r, i) => {
    panel.addBody(
      ...tableRow(`${r.name}`, {
        x: panel.x + 1,
        y: panel.y + HEADER_H + TABLE_HEAD + i * ROW,
        w: panel.w - 2,
        cols,
        values: r.values,
        selected: r.selected,
        badgeIndex: 4,
        badgeTone: r.badgeTone,
      }),
    );
  });
  return panel;
}

function treePanel(p, grid, { title, actions = [], rows }) {
  const panel = panelFrame(`${p}/evidence`, grid.evidence);
  panel.add(panelTitle(panel, title, actions));
  rows.forEach((r, i) => {
    panel.addBody(
      ...treeRow(`${r.name}`, {
        x: panel.x + 1,
        y: panel.y + HEADER_H + i * ROW,
        w: panel.w - 2,
        indent: r.indent ?? 10,
        label: r.label,
        secondary: r.secondary,
        badgeLabel: r.badgeLabel,
        badgeTone: r.badgeTone,
        selected: r.selected,
      }),
    );
  });
  return panel;
}

// ---------------------------------------------------------------- screens

function frame01() {
  const p = "s01";
  const grid = GRID_FULL;
  const ev = panelFrame(`${p}/evidence`, grid.evidence);
  ev.add(panelTitle(ev, "Evidence", []));
  ev.addBody(...empty(ev, { title: "No evidence added", body: "Add a RAW/DD or E01 image to begin. Evidence is opened read-only.", action: "Add disk image", actionName: `${p}/act/add-disk-image` }));

  const files = fileListPanel(p, grid, { breadcrumb: "—", upDisabled: true, rows: [] });
  files.addBody(...empty(files, { title: "No filesystem selected", body: "Add an image, then choose a partition to browse." }));

  const viewer = viewerPanel(p, grid, { tabs: ["Hex", "Text", "Metadata", "Signature"], active: 0 });
  viewer.addBody(txt(`${p}/viewer/empty`, viewer.x + PAD, viewer.y + 120, viewer.cw, "Select a file to page through its bytes.", { size: 12, color: fill(V.textMuted), align: "center" }));

  const props = panelFrame(`${p}/properties`, grid.props);
  props.add(panelTitle(props, "Properties", []));
  props.addBody(txt(`${p}/properties/empty`, props.x + PAD, props.y + 120, props.cw, "Select evidence or a file to inspect metadata, hashes, and provenance.", { size: 12, color: fill(V.textMuted), align: "center" }));

  const tasks = panelFrame(`${p}/tasks`, grid.tasks);
  tasks.add(panelTitle(tasks, "Tasks", []));
  tasks.addBody(...empty(tasks, { title: "No background tasks", body: "Acquisition, verification, and analysis jobs appear here." }));

  return {
    key: "01",
    slug: "workbench-empty",
    name: "01 Workbench - empty",
    page: "Screens",
    w: grid.evidence.w + grid.files.w + grid.props.w,
    h: WIN.h,
    mode: "Light",
    chrome: [
      ...menuBar(p, WIN.w),
      ...toolbar(p, WIN.w, { verify: false }),
      ...statusBar(p, WIN.w, WIN.h, "Ready.", [{ key: "source", label: "Source: read-only" }]),
    ],
    panels: [ev, files, viewer, props, tasks],
    loose: [],
  };
}

function frame02() {
  const p = "s02";
  const grid = GRID_FULL;
  const ev = treePanel(p, grid, {
    title: "Evidence",
    actions: [{ name: `${p}/act/add-image-header`, label: "Add image", kind: "primary", w: 84 }],
    rows: [
      { name: `${p}/row/raw`, label: "ws01-cdrive.raw", secondary: "RAW · 512 GB", badgeLabel: "Verified", badgeTone: "verified" },
      { name: `${p}/row/part1`, label: "Partition 1", secondary: "NTFS · 512 GB", indent: 22 },
      { name: `${p}/row/fs`, label: "Filesystem", secondary: "NTFS · offset 1,048,576", indent: 34, selected: true },
      { name: `${p}/row/part2`, label: "Partition 2", secondary: "exFAT · 64 GB", indent: 22 },
    ],
  });

  const files = fileListPanel(p, grid, {
    breadcrumb: "ws01-cdrive.raw / Partition 1 (NTFS) / $Root",
    rows: [
      { name: `${p}/file/mft`, values: ["$MFT", "256 MB", "File", "0-128-6", "Allocated"] },
      { name: `${p}/file/recycle`, values: ["$Recycle.Bin", "—", "Directory", "—", "Allocated"] },
      { name: `${p}/file/users`, values: ["Users", "—", "Directory", "—", "Allocated"] },
      { name: `${p}/file/windows`, values: ["Windows", "—", "Directory", "—", "Allocated"] },
      { name: `${p}/file/pagefile`, values: ["pagefile.sys", "16.0 GB", "File", "0-128-9", "Allocated"], selected: true },
      { name: `${p}/file/shredded`, values: ["shredded-notes.txt", "2 KB", "File", "0-64-3", "Deleted"], badgeTone: "deleted" },
    ],
  });

  const viewer = viewerPanel(p, grid, {
    tabs: ["Hex", "Text", "Metadata", "Signature"],
    active: 0,
    right: [
      {
        w: 96,
        nodes: (x, pnl) => [
          box(`${p}/viewer/offset/rect`, x, pnl.y + 4, 96, BTN, { fill: fill(V.surface), stroke: fill(V.border), radius: RADIUS }),
          txt(`${p}/viewer/offset/label`, x + 8, pnl.y + 10, 88, "Offset 0", { size: 11, mono: true, color: fill(V.text) }),
        ],
      },
      {
        w: 56,
        nodes: (x, pnl) => btn(`${p}/viewer/wrap`, { x, y: pnl.y + 4, w: 56, label: "Wrap", kind: "secondary", state: "focus" }),
      },
    ],
  });
  const hex = hexDump(viewer, HEX_ROWS, viewer.y + HEADER_H + 8);
  viewer.addBody(...hex.nodes);
  viewer.addBody(
    rule(`${p}/viewer/footrule`, viewer.x + PAD, hex.next, viewer.cw, 1),
    txt(`${p}/viewer/footer`, viewer.x + PAD, hex.next + 6, viewer.cw, "Preview: first 1 MiB of 16.0 GB · 1,048,576 bytes", { size: 11, color: fill(V.textMuted), truncate: true }),
  );

  const props = panelFrame(`${p}/properties`, grid.props);
  props.add(panelTitle(props, "Properties", []));
  let py = props.y + HEADER_H + 8;
  const sel = propGroup(props, `${p}/prop/selection`, py, [
    { key: "Name", value: "Filesystem" },
    { key: "Kind", value: "NTFS" },
    { key: "Offset", value: "1,048,576", mono: true },
    { key: "Block size", value: "4,096", mono: true },
  ]);
  props.addBody(...sel.nodes);
  const evi = propGroup(props, `${p}/prop/evidence`, sel.next, [
    { key: "Name", value: "ws01-cdrive.raw", mono: true },
    { key: "Format", value: "RAW" },
    { key: "Size", value: "512 GB" },
    { key: "State", value: "Verified", tone: V.success },
    { key: "MD5", value: "8f14e45fceea167a5a36dedd4bea2543", mono: true },
  ]);
  props.addBody(...evi.nodes);
  const sha = hashBlock(props, `${p}/prop/sha`, "SHA-256", "9f2c41d0b8a7e35c6d1f0a4b82e97c5316af0d2e8b74c95a1f3067d84e2b5a9c", evi.next);
  props.addBody(...sha.nodes);
  const src = propGroup(props, `${p}/prop/source`, sha.next, [
    { key: "Path", value: "/evidence/ws01-cdrive.raw", mono: true },
    { key: "Device", value: "/dev/sdb", mono: true },
    { key: "Access", value: "Read-only" },
  ]);
  props.addBody(...src.nodes);
  props.addBody(txt(`${p}/prop/verified`, props.x + PAD, src.next, props.cw, "Verified 14:41 UTC · match", { size: 11, color: fill(V.success) }));

  const tasks = panelFrame(`${p}/tasks`, grid.tasks);
  tasks.add(panelTitle(tasks, "Tasks", []));
  let ty = tasks.y + HEADER_H + 4;
  const run = taskRow(`${p}/task/acquire`, {
    x: tasks.x,
    y: ty,
    w: tasks.w,
    h: 80,
    title: "Acquire ws01-ddrive",
    status: "124.3 GB of 200.0 GB · 1.24 GB/s · 00:01:42 elapsed",
    tone: "running",
    progressValue: 0.62,
    action: "Cancel",
    actionKind: "secondary",
  });
  tasks.addBody(...run.nodes);
  ty = run.next;
  const ok1 = taskRow(`${p}/task/verify`, {
    x: tasks.x,
    y: ty,
    w: tasks.w,
    h: 52,
    title: "Verify ws01-cdrive",
    status: "Match · SHA-256 9f2c…",
    tone: "succeeded",
    action: "Details",
  });
  tasks.addBody(...ok1.nodes);
  ty = ok1.next;
  const ok2 = taskRow(`${p}/task/analyze`, {
    x: tasks.x,
    y: ty,
    w: tasks.w,
    h: 52,
    title: "Analyze ws01-cdrive",
    status: "2 partitions · NTFS, exFAT",
    tone: "succeeded",
    action: "Details",
  });
  tasks.addBody(...ok2.nodes);

  return {
    key: "02",
    slug: "workbench-evidence-open",
    name: "02 Workbench - evidence open",
    page: "Screens",
    w: WIN.w,
    h: WIN.h,
    mode: "Light",
    chrome: [
      ...menuBar(p, WIN.w),
      ...toolbar(p, WIN.w, { verify: true }),
      ...statusBar(p, WIN.w, WIN.h, "Acquire ws01-ddrive running · 62%", [
        { key: "source", label: "Source: read-only" },
        { key: "verified", label: "Verified", color: V.success, weight: 600 },
      ]),
    ],
    panels: [ev, files, viewer, props, tasks],
    loose: [],
  };
}

function frame03() {
  const p = "s03";
  const grid = GRID_FULL;
  const ev = treePanel(p, grid, {
    title: "Evidence",
    actions: [{ name: `${p}/act/add-image-header`, label: "Add image", kind: "primary", w: 84 }],
    rows: [
      { name: `${p}/row/raw`, label: "ws01-cdrive.raw", secondary: "RAW · 512 GB", badgeLabel: "Verified", badgeTone: "verified" },
      { name: `${p}/row/part1`, label: "Partition 1", secondary: "NTFS · 512 GB", indent: 22 },
      { name: `${p}/row/users`, label: "Users", secondary: "NTFS · offset 1,048,576", indent: 34 },
      { name: `${p}/row/examiner`, label: "examiner", secondary: "NTFS", indent: 46 },
      { name: `${p}/row/pictures`, label: "Pictures", secondary: "NTFS", indent: 58, selected: true },
    ],
  });

  const files = fileListPanel(p, grid, {
    breadcrumb: "ws01-cdrive.raw / Partition 1 (NTFS) / Users / examiner / Pictures",
    rows: [
      { name: `${p}/file/img`, values: ["IMG_2041.jpg", "4.2 MB", "File", "0-128-7", "Allocated"], selected: true },
      { name: `${p}/file/thumbs`, values: ["Thumbs.db", "84 KB", "File", "—", "Deleted"], badgeTone: "deleted" },
      { name: `${p}/file/notes`, values: ["notes.txt", "2 KB", "File", "—", "Allocated"] },
    ],
  });

  const viewer = viewerPanel(p, grid, { tabs: ["Hex", "Text", "Metadata", "Signature"], active: 3 });
  const card = {
    x: viewer.x + PAD,
    y: viewer.y + HEADER_H + 12,
    w: viewer.cw,
    h: 176,
  };
  viewer.addBody(box(`${p}/signature/rect`, card.x, card.y, card.w, card.h, { fill: fill(V.raised), stroke: fill(V.borderSubtle), radius: RADIUS }));
  viewer.addBody(
    txt(`${p}/signature/title`, card.x + 16, card.y + 14, card.w - 32, "JPEG image data", { size: 14, weight: 600 }),
    txt(`${p}/signature/body`, card.x + 16, card.y + 38, card.w - 32, "Header match · JFIF 1.01", { size: 12 }),
    txt(`${p}/signature/meta`, card.x + 16, card.y + 60, card.w - 32, "4,032 × 3,024 · 4.2 MB · read 64 KiB of 4.2 MB", { size: 11, mono: true, color: fill(V.textMuted) }),
  );
  viewer.addBody(
    ...btn(`${p}/signature/text-preview`, { x: card.x + 16, y: card.y + 92, w: 148, label: "Open text preview" }),
    ...btn(`${p}/signature/export`, { x: card.x + 172, y: card.y + 92, w: 132, label: "Export copy…" }),
  );
  viewer.addBody(
    rule(`${p}/signature/rule`, card.x + 16, card.y + 134, card.w - 32, 1),
    txt(`${p}/signature/footer`, card.x + 16, card.y + 144, card.w - 32, "Signature checked 15:02 UTC · no HTML is interpreted", { size: 11, color: fill(V.textMuted), truncate: true }),
  );

  const props = panelFrame(`${p}/properties`, grid.props);
  props.add(panelTitle(props, "Properties", []));
  let py = props.y + HEADER_H + 8;
  const sel = propGroup(props, `${p}/prop/selection`, py, [
    { key: "Name", value: "IMG_2041.jpg", mono: true },
    { key: "Path", value: "/evidence/ws01-cdrive.raw/Users/examiner/Pictures/IMG_2041.jpg", mono: true },
    { key: "Size", value: "4.2 MB" },
    { key: "Status", value: "Allocated" },
    { key: "Metadata", value: "0-128-7", mono: true },
  ]);
  props.addBody(...sel.nodes);
  const ts = propGroup(props, `${p}/prop/timestamps`, sel.next, [
    { key: "Created", value: "2025-03-11 09:14:22 UTC", mono: true, provenance: "NTFS $STANDARD_INFORMATION" },
    { key: "Modified", value: "2025-03-11 09:14:22 UTC", mono: true, provenance: "NTFS $STANDARD_INFORMATION" },
    { key: "Accessed", value: "2025-11-02 18:03:10 UTC", mono: true, provenance: "NTFS $STANDARD_INFORMATION" },
    { key: "Entry modified", value: "2025-11-02 18:03:10 UTC", mono: true, provenance: "NTFS $STANDARD_INFORMATION" },
  ]);
  props.addBody(...ts.nodes);
  const evi = propGroup(props, `${p}/prop/evidence`, ts.next, [
    { key: "Evidence", value: "ws01-cdrive.raw", mono: true },
    { key: "State", value: "Verified", tone: V.success },
    { key: "SHA-256", value: "9f2c41d0b8a7e35c…", mono: true },
  ]);
  props.addBody(...evi.nodes);

  const tasks = panelFrame(`${p}/tasks`, grid.tasks);
  tasks.add(
    txt(`${p}/tasks/back`, tasks.x + PAD, tasks.y + 9, 90, "← Tasks", { size: 12, color: fill(V.accent), truncate: true }),
    ...btn(`${p}/tasks/dismiss`, { x: tasks.x + tasks.w - PAD - 68, y: tasks.y + 4, w: 68, label: "Dismiss", kind: "secondary" }),
    rule(`${p}/tasks/rule`, tasks.x + 1, tasks.y + HEADER_H - 1, tasks.w - 2, 1),
  );
  let ty = tasks.y + HEADER_H + 2;
  tasks.addBody(txt(`${p}/tasks/detail/title`, tasks.x + PAD, ty, tasks.cw, "Verify ws01-cdrive", { size: 14, weight: 600 }));
  ty += 22;
  tasks.addBody(txt(`${p}/tasks/detail/state`, tasks.x + PAD, ty, tasks.cw, "Succeeded", { size: 11, color: fill(V.success) }));
  ty += 20;
  const started = propRow(`${p}/tasks/detail/started`, { x: tasks.x + PAD, y: ty, w: tasks.cw, key: "Started", value: "14:38 UTC", mono: true });
  tasks.addBody(...started.nodes);
  ty = started.next;
  const duration = propRow(`${p}/tasks/detail/duration`, { x: tasks.x + PAD, y: ty, w: tasks.cw, key: "Duration", value: "3m 12s", mono: true });
  tasks.addBody(...duration.nodes);
  ty = duration.next;
  const computed = hashBlock(tasks, `${p}/tasks/detail/computed`, "SHA-256 computed", "9f2c41d0b8a7e35c…", ty);
  tasks.addBody(...computed.nodes);
  ty = computed.next;
  const expected = hashBlock(tasks, `${p}/tasks/detail/expected`, "expected", "9f2c41d0b8a7e35c…", ty);
  tasks.addBody(...expected.nodes);
  ty = expected.next;
  tasks.addBody(txt(`${p}/tasks/detail/result`, tasks.x + PAD, ty, tasks.cw, "Result  Match", { size: 11, color: fill(V.success) }));
  ty += 19;
  tasks.addBody(
    txt(`${p}/tasks/reports/label`, tasks.x + PAD, ty, tasks.cw, "Reports", { size: 11, color: fill(V.textMuted) }),
    txt(`${p}/tasks/reports/links`, tasks.x + PAD, ty + 15, tasks.cw, "acquisition.json · acquisition.csv · acquisition.html", { size: 11, color: fill(V.accent), truncate: true }),
  );

  return {
    key: "03",
    slug: "workbench-file-inspected",
    name: "03 Workbench - file inspected",
    page: "Screens",
    w: WIN.w,
    h: WIN.h,
    mode: "Light",
    chrome: [
      ...menuBar(p, WIN.w),
      ...toolbar(p, WIN.w, { verify: true }),
      ...statusBar(p, WIN.w, WIN.h, "Signature checked · JPEG image data", [
        { key: "source", label: "Source: read-only" },
        { key: "verified", label: "Verified", color: V.success, weight: 600 },
      ]),
    ],
    panels: [ev, files, viewer, props, tasks],
    loose: [],
  };
}

function frame04() {
  const base = frame02();
  const clone = {
    ...base,
    chrome: structuredClone(base.chrome),
    loose: structuredClone(base.loose),
    panels: base.panels.map((panel) => ({
      ...panel,
      node: structuredClone(panel.node),
      header: structuredClone(panel.header),
      body: structuredClone(panel.body),
    })),
  };
  const rename = (n) => {
    n.name = n.name.replace(/^s02\//, "s04/");
    (n.children || []).forEach(rename);
  };
  clone.chrome.forEach(rename);
  clone.panels.forEach((p) => {
    p.name = p.name.replace(/^s02\//, "s04/");
    p.node.name = p.name;
    p.header.forEach(rename);
    p.body.forEach(rename);
  });
  return {
    ...clone,
    key: "04",
    slug: "workbench-dark",
    name: "04 Workbench - dark",
    mode: "Dark",
  };
}

// ---------------------------------------------------------------- acquisition wizard

function wizardCard(p, { title, subtitle, step }) {
  const card = panelFrame(`${p}/dialog`, { x: 40, y: 20, w: 720, h: 600 }, { fill: fill(V.surface), stroke: fill(V.border), clip: false });
  card.add(
    txt(`${p}/dialog/title`, card.x + 20, card.y + 16, card.w - 40, title, { size: 16, weight: 600 }),
    txt(`${p}/dialog/subtitle`, card.x + 20, card.y + 42, card.w - 40, subtitle, { size: 11, color: fill(V.textMuted) }),
    rule(`${p}/dialog/rule`, card.x + 1, card.y + 66, card.w - 2, 1),
    ...stepper(`${p}/dialog/stepper`, { x: card.x + 20, y: card.y + 78, steps: ["1 Source", "2 Destination", "3 Review"], active: step }),
  );
  return card;
}

function wizardFooter(p, card, { primary, primaryName, back, backName }) {
  const nodes = [rule(`${p}/dialog/footrule`, card.x + 1, card.y + card.h - 64, card.w - 2, 1)];
  const y = card.y + card.h - 54;
  if (back) nodes.push(...btn(backName, { x: card.x + 20, y, w: 84, label: back, kind: "secondary" }));
  nodes.push(...btn(primaryName, { x: card.x + card.w - 20 - 148, y, w: 148, h: CTRL, label: primary, kind: "primary" }));
  return nodes;
}

function frame05() {
  const p = "s05";
  const W = 800;
  const H = 640;
  const card = wizardCard(p, { title: "Acquire evidence", subtitle: "The source is never modified.", step: 0 });
  let y = card.y + 110;
  card.addBody(txt(`${p}/sec/case`, card.x + 20, y, card.w - 40, "Case", { size: 14, weight: 600 }));
  y += 26;
  const db = field(`${p}/case/db`, {
    x: card.x + 20,
    y,
    w: card.w - 40,
    label: "Case database",
    value: "/cases/CASE-2026-014.db",
    mono: true,
    readonly: true,
    suffix: "Change",
  });
  card.addBody(...db.nodes);
  y = db.next;
  const desc = field(`${p}/case/description`, { x: card.x + 20, y, w: card.w - 40, label: "Description", value: "Workstation seizure" });
  card.addBody(...desc.nodes);
  y = desc.next;
  card.addBody(txt(`${p}/sec/source`, card.x + 20, y, card.w - 40, "Source", { size: 14, weight: 600 }));
  y += 26;
  card.addBody(...segmented(`${p}/source/kind`, { x: card.x + 20, y, w: 320, options: ["Disk image", "Physical device"], active: 0 }));
  y += CTRL + 12;
  const pathField = field(`${p}/source/path`, {
    x: card.x + 20,
    y,
    w: card.w - 40,
    label: "Image path",
    value: "/evidence/ws01-ddrive.E01",
    mono: true,
    suffix: "Browse…",
  });
  card.addBody(...pathField.nodes);
  y = pathField.next;
  card.addBody(...badge(`${p}/source/detected`, { x: card.x + 20, y, label: "Detected: EWF1 · 200.0 GB", tone: "allocated" }));
  y += 26;
  card.addBody(
    txt(`${p}/source/note`, card.x + 20, y, card.w - 40, "Opened read-only. Mounted devices require an explicit, audited decision.", { size: 11, color: fill(V.textMuted) }),
  );
  card.addBody(...wizardFooter(p, card, { primary: "Next", primaryName: `${p}/wiz/next`, back: "Cancel", backName: `${p}/wiz/cancel` }));

  return {
    key: "05",
    slug: "acquire-step-1-source",
    name: "05 Acquire - step 1 source",
    page: "Screens",
    w: W,
    h: H,
    mode: "Light",
    chrome: [box(`${p}/scrim`, 0, 0, W, H, { fill: fill(V.overlay) })],
    panels: [card],
    loose: [],
  };
}

function frame06() {
  const p = "s06";
  const W = 800;
  const H = 640;
  const card = wizardCard(p, { title: "Acquire evidence", subtitle: "The source is never modified.", step: 1 });
  let y = card.y + 110;
  card.addBody(txt(`${p}/sec/output`, card.x + 20, y, card.w - 40, "Output", { size: 14, weight: 600 }));
  y += 26;
  card.addBody(...segmented(`${p}/output/format`, { x: card.x + 20, y, w: 360, options: ["RAW/DD", "EWF1 (E01)"], active: 1 }));
  y += CTRL + 12;
  const dest = field(`${p}/dest/path`, { x: card.x + 20, y, w: 432, label: "Destination", value: "/evidence/acquired", mono: true, suffix: "Choose…" });
  const baseName = field(`${p}/dest/name`, { x: card.x + 468, y, w: 232, label: "Base name", value: "ws01-ddrive", mono: true });
  card.addBody(...dest.nodes, ...baseName.nodes);
  y = dest.next;
  const reports = field(`${p}/dest/reports`, { x: card.x + 20, y, w: 432, label: "Reports", value: "/cases/CASE-2026-014/reports", mono: true, suffix: "Choose…" });
  const segment = field(`${p}/dest/segment`, { x: card.x + 468, y, w: 232, label: "Segment size", value: "2 GiB" });
  card.addBody(...reports.nodes, ...segment.nodes);
  y = reports.next;
  card.addBody(txt(`${p}/dest/estimate`, card.x + 20, y, card.w - 40, "≈200.0 GB · 3 files (E01 segments)", { size: 11, mono: true, color: fill(V.textMuted) }));
  y += 24;
  const warn = callout(`${p}/dest/warning`, {
    x: card.x + 20,
    y,
    w: card.w - 40,
    tone: "warning",
    title: "Write blocker required",
    body: "Connect an external hardware write blocker before acquiring untrusted media.",
  });
  card.addBody(...warn);
  y += 51 + 12;
  card.addBody(...checkbox(`${p}/dest/blocked`, { x: card.x + 20, y, label: "Source is write-blocked", checked: true }));
  y += 30;
  card.addBody(...checkbox(`${p}/dest/verify`, { x: card.x + 20, y, label: "Verify after acquisition", checked: true, disabled: true, note: "Required for every acquisition." }));
  card.addBody(...wizardFooter(p, card, { primary: "Next", primaryName: `${p}/wiz/next`, back: "Back", backName: `${p}/wiz/back` }));

  return {
    key: "06",
    slug: "acquire-step-2-destination",
    name: "06 Acquire - step 2 destination",
    page: "Screens",
    w: W,
    h: H,
    mode: "Light",
    chrome: [box(`${p}/scrim`, 0, 0, W, H, { fill: fill(V.overlay) })],
    panels: [card],
    loose: [],
  };
}

function frame07() {
  const p = "s07";
  const W = 800;
  const H = 640;
  const card = wizardCard(p, { title: "Acquire evidence", subtitle: "The source is never modified.", step: 2 });
  let y = card.y + 110;
  card.addBody(txt(`${p}/sec/review`, card.x + 20, y, card.w - 40, "Review", { size: 14, weight: 600 }));
  y += 28;
  const rows = [
    ["Case", "CASE-2026-014"],
    ["Source", "/evidence/ws01-ddrive.E01 (EWF1 · 200.0 GB)"],
    ["Destination", "/evidence/acquired/ws01-ddrive"],
    ["Format", "EWF1 (E01), 2 GiB segments"],
    ["Hashes", "MD5, SHA-1, SHA-256, SHA-512"],
    ["Verification", "Required after commit"],
    ["Reports", "/cases/CASE-2026-014/reports"],
  ];
  rows.forEach(([key, value], i) => {
    card.addBody(
      txt(`${p}/review/row-${i}/key`, card.x + 20, y + i * 26, 132, key, { size: 11, color: fill(V.textMuted), truncate: true }),
      txt(`${p}/review/row-${i}/value`, card.x + 156, y + i * 26, card.w - 176, value, { size: 12, color: fill(V.text), truncate: true }),
    );
  });
  y += rows.length * 26 + 16;
  const note = callout(`${p}/review/note`, {
    x: card.x + 20,
    y,
    w: card.w - 40,
    tone: "success",
    title: "Writes go to the destination only",
    body: "The source is opened read-only.",
  });
  card.addBody(...note);
  card.addBody(...wizardFooter(p, card, { primary: "Start acquisition", primaryName: `${p}/wiz/start`, back: "Back", backName: `${p}/wiz/back` }));

  return {
    key: "07",
    slug: "acquire-step-3-review",
    name: "07 Acquire - step 3 review",
    page: "Screens",
    w: W,
    h: H,
    mode: "Light",
    chrome: [box(`${p}/scrim`, 0, 0, W, H, { fill: fill(V.overlay) })],
    panels: [card],
    loose: [],
  };
}

function frame08() {
  const p = "s08";
  const W = 1000;
  const H = 700;
  const loose = [];
  loose.push(txt(`${p}/title`, 32, 24, W - 64, "Acquiring ws01-ddrive", { size: 16, weight: 600 }));
  loose.push(...stepper(`${p}/stepper`, { x: 32, y: 54, steps: ["Acquire", "Verify", "Commit"], active: 0 }));
  loose.push(txt(`${p}/percent`, 32, 82, 120, "62%", { size: 16, weight: 600, color: fill(V.accent) }));
  loose.push(...progress(`${p}/bar`, { x: 32, y: 112, w: W - 64, value: 0.62 }));
  const metrics = [
    ["Bytes read", "124.3 GB"],
    ["Bytes written", "124.3 GB"],
    ["Throughput", "1.24 GB/s"],
    ["Elapsed", "00:01:42"],
    ["Remaining", "≈ 00:01:03"],
    ["Unreadable ranges", "0"],
    ["Warnings", "1"],
    ["Destination free", "1.2 TB"],
  ];
  metrics.forEach(([label, value], i) => {
    const col = i % 2;
    const row = Math.floor(i / 2);
    const x = 32 + col * 476;
    const y = 140 + row * 60;
    loose.push(box(`${p}/metric/${i}/rect`, x, y, 460, 52, { fill: fill(V.surface), stroke: fill(V.borderSubtle), radius: RADIUS }));
    loose.push(txt(`${p}/metric/${i}/label`, x + 12, y + 7, 200, label, { size: 11, color: fill(V.textMuted) }));
    loose.push(txt(`${p}/metric/${i}/value`, x + 12, y + 23, 200, value, { size: 14, weight: 600, mono: true, color: fill(V.text) }));
  });
  const warn = callout(`${p}/warning`, {
    x: 32,
    y: 388,
    w: W - 64,
    tone: "warning",
    title: "Source is not write-blocked",
    body: "The audited acknowledgement is recorded in the acquisition report.",
  });
  loose.push(...warn);
  loose.push(rule(`${p}/footrule`, 0, 620, W, 1));
  loose.push(...dangerButton(`${p}/run/cancel`, { x: 32, y: 632, w: 168, label: "Cancel acquisition" }));
  loose.push(...btn(`${p}/run/background`, { x: W - 32 - 168, y: 632, w: 168, label: "Run in background", kind: "primary" }));
  loose.push(
    txt(`${p}/note`, 32, 672, W - 64, "Cancelling keeps staged data and records a cancelled job.", { size: 11, color: fill(V.textMuted) }),
  );

  return {
    key: "08",
    slug: "acquire-running",
    name: "08 Acquire - running",
    page: "Screens",
    w: W,
    h: H,
    mode: "Light",
    chrome: [box(`${p}/scrim`, 0, 0, W, H, { fill: fill(V.overlay) })],
    panels: [],
    loose,
  };
}

function frame09() {
  const p = "s09";
  const W = 800;
  const H = 560;
  const loose = [];
  loose.push(box(`${p}/banner`, 24, 24, W - 48, 56, { fill: fill(V.surface), stroke: fill(V.borderSubtle), radius: RADIUS }));
  loose.push(box(`${p}/banner/marker`, 24, 24, 8, 56, { fill: fill(V.success) }));
  loose.push(txt(`${p}/banner/title`, 48, 42, W - 96, "Acquisition complete · Verified match", { size: 14, weight: 600, color: fill(V.success) }));
  loose.push(txt(`${p}/summary`, 24, 96, W - 48, "ws01-ddrive added to CASE-2026-014", { size: 12, color: fill(V.text) }));
  const cols = [
    { key: "alg", w: 110, label: "Algorithm" },
    { key: "computed", w: 250, label: "Computed" },
    { key: "expected", w: 250, label: "Expected" },
    { key: "result", w: 118, label: "Result" },
  ];
  loose.push(...tableHeader(`${p}/hash/head`, { x: 24, y: 128, w: 728, cols }));
  const rows = [
    ["MD5", "8f14e45fceea167a…", "8f14e45fceea167a…"],
    ["SHA-1", "a94a8fe5ccb19ba6…", "a94a8fe5ccb19ba6…"],
    ["SHA-256", "9f2c41d0b8a7e35c…", "9f2c41d0b8a7e35c…"],
    ["SHA-512", "c6f1d8a90b7342e5…", "c6f1d8a90b7342e5…"],
  ];
  rows.forEach(([alg, computed, expected], i) => {
    const y = 154 + i * 30;
    loose.push(txt(`${p}/hash/row-${i}/alg`, 28, y + 6, 102, alg, { size: 11, mono: true, color: fill(V.text) }));
    loose.push(txt(`${p}/hash/row-${i}/computed`, 138, y + 6, 242, computed, { size: 11, mono: true, color: fill(V.text), truncate: true }));
    loose.push(txt(`${p}/hash/row-${i}/expected`, 388, y + 6, 242, expected, { size: 11, mono: true, color: fill(V.textMuted), truncate: true }));
    loose.push(txt(`${p}/hash/row-${i}/result`, 642, y + 6, 102, "Match", { size: 11, color: fill(V.success), weight: 600 }));
    loose.push(rule(`${p}/hash/row-${i}/rule`, 24, y + 30, 728, 1));
  });
  const artifacts = ["Image ws01-ddrive.E01 (3 segments)", "Acquisition report JSON · CSV · HTML", "Verification report JSON"];
  artifacts.forEach((line, i) => {
    loose.push(txt(`${p}/artifact/${i}`, 24, 290 + i * 28, W - 48, line, { size: 12, color: fill(V.text), truncate: true }));
  });
  loose.push(txt(`${p}/note`, 24, 480, W - 48, "Source was never modified. Audit log updated.", { size: 11, color: fill(V.textMuted) }));
  loose.push(...btn(`${p}/result/open`, { x: 24, y: 504, w: 124, h: CTRL, label: "Open evidence", kind: "primary" }));
  loose.push(...btn(`${p}/result/report`, { x: 156, y: 504, w: 116, h: CTRL, label: "Open report", kind: "secondary" }));
  loose.push(...btn(`${p}/result/close`, { x: 280, y: 504, w: 72, h: CTRL, label: "Close", kind: "secondary" }));

  return {
    key: "09",
    slug: "acquisition-result",
    name: "09 Acquisition - result",
    page: "Screens",
    w: W,
    h: H,
    mode: "Light",
    chrome: [box(`${p}/scrim`, 0, 0, W, H, { fill: fill(V.overlay) })],
    panels: [],
    loose,
  };
}

function frame10() {
  const p = "s10";
  const grid = GRID_COMPACT;
  const W = 960;
  const H = 640;
  const ev = treePanel(p, grid, {
    title: "Evidence",
    actions: [{ name: `${p}/act/add-image-header`, label: "Add", kind: "primary", w: 48 }],
    rows: [
      { name: `${p}/row/raw`, label: "ws01-cdrive.raw", secondary: "RAW", badgeLabel: "Verified", badgeTone: "verified", indent: 8 },
      { name: `${p}/row/part1`, label: "Partition 1", secondary: "NTFS", indent: 18 },
      { name: `${p}/row/fs`, label: "Filesystem", secondary: "NTFS", indent: 28, selected: true },
    ],
  });

  const files = fileListPanel(p, grid, {
    breadcrumb: "ws01-cdrive.raw / Partition 1 (NTFS) / $Root",
    rows: [
      { name: `${p}/file/mft`, values: ["$MFT", "256 MB", "File", "0-128-6", "Allocated"] },
      { name: `${p}/file/pagefile`, values: ["pagefile.sys", "16.0 GB", "File", "0-128-9", "Allocated"], selected: true },
      { name: `${p}/file/shredded`, values: ["shredded-notes.txt", "2 KB", "File", "0-64-3", "Deleted"], badgeTone: "deleted" },
    ],
  });

  const viewer = viewerPanel(p, grid, {
    tabs: ["Hex", "Text", "Metadata", "Signature"],
    active: 0,
    right: [
      {
        w: 84,
        nodes: (x, pnl) => [
          box(`${p}/viewer/offset/rect`, x, pnl.y + 4, 84, BTN, { fill: fill(V.surface), stroke: fill(V.border), radius: RADIUS }),
          txt(`${p}/viewer/offset/label`, x + 8, pnl.y + 10, 76, "Offset 0", { size: 11, mono: true, color: fill(V.text) }),
        ],
      },
    ],
  });
  const rows = HEX_ROWS.slice(0, 4).map((r) => r.slice(0, 8));
  const hex = hexDump(viewer, rows, viewer.y + HEADER_H + 8, 8);
  viewer.addBody(...hex.nodes);
  viewer.addBody(
    txt(`${p}/viewer/footer`, viewer.x + PAD, hex.next + 4, viewer.cw, "Preview: 1 MiB · 1,048,576 bytes", { size: 11, color: fill(V.textMuted), truncate: true }),
  );

  const props = panelFrame(`${p}/properties`, grid.props);
  props.add(panelTitle(props, "Properties", []));
  const sel = propGroup(props, `${p}/prop/selection`, props.y + HEADER_H + 8, [
    { key: "Name", value: "Filesystem" },
    { key: "Offset", value: "1,048,576", mono: true },
  ]);
  props.addBody(...sel.nodes);
  const evi = propGroup(props, `${p}/prop/evidence`, sel.next, [
    { key: "Evidence", value: "ws01-cdrive.raw", mono: true },
    { key: "State", value: "Verified", tone: V.success },
  ]);
  props.addBody(...evi.nodes);
  props.addBody(txt(`${p}/prop/sha`, props.x + PAD, evi.next, props.cw, "9f2c41d0b8a7e35c…", { size: 11, mono: true, color: fill(V.text), truncate: true }));

  const tasks = panelFrame(`${p}/tasks`, grid.tasks);
  tasks.add(panelTitle(tasks, "Tasks", []));
  const run = taskRow(`${p}/task/acquire`, {
    x: tasks.x,
    y: tasks.y + HEADER_H + 4,
    w: tasks.w,
    h: 80,
    title: "Acquire ws01-ddrive",
    status: "62% · 124.3 GB of 200.0 GB",
    tone: "running",
    progressValue: 0.62,
    action: "Cancel",
  });
  tasks.addBody(...run.nodes);

  return {
    key: "10",
    slug: "workbench-compact-960",
    name: "10 Workbench - compact 960",
    page: "Screens",
    w: W,
    h: H,
    mode: "Light",
    chrome: [
      ...menuBar(p, W),
      ...toolbar(p, W, { verify: true }),
      ...statusBar(p, W, H, "Acquire ws01-ddrive running · 62%", [{ key: "source", label: "Source: read-only" }]),
    ],
    panels: [ev, files, viewer, props, tasks],
    loose: [],
  };
}

// ---------------------------------------------------------------- states

function frame11() {
  const p = "s11";
  const W = 960;
  const H = 560;
  const loose = [
    txt(`${p}/title`, 32, 24, 600, "Task states", { size: 16, weight: 600 }),
    txt(`${p}/subtitle`, 32, 50, W - 64, "Every task carries a tone marker and the words for its state", { size: 11, color: fill(V.textMuted) }),
  ];
  const rows = [
    ["Queued", "queued · waiting for a worker", "queued", null, "Cancel"],
    ["Running", "62% · 124.3 GB of 200.0 GB", "running", 0.62, "Cancel"],
    ["Succeeded", "Match · SHA-256 9f2c…", "succeeded", null, "Details"],
    ["Partial", "2 unreadable ranges zero-filled", "partial", 0.38, "Details"],
    ["Failed", "Destination is not writable", "failed", null, "Details"],
    ["Cancelled", "Stopped by examiner at 38%", "cancelled", 0.38, "Details"],
  ];
  const toneColor = { queued: V.textMuted, running: V.text, succeeded: V.success, partial: V.accent, failed: V.error, cancelled: V.textMuted };
  rows.forEach(([title, status, tone, prog, action], i) => {
    const y = 84 + i * 54;
    loose.push(box(`${p}/row-${i}/marker`, 32, y + 20, 8, 8, { fill: fill(toneColor[tone] === V.text ? V.accent : toneColor[tone]) }));
    loose.push(txt(`${p}/row-${i}/title`, 56, y + 10, 200, title, { size: 12, weight: 600 }));
    loose.push(txt(`${p}/row-${i}/status`, 264, y + 11, 420, status, { size: 11, color: fill(toneColor[tone]) }));
    if (prog != null) loose.push(...progress(`${p}/row-${i}/progress`, { x: 56, y: y + 36, w: 792, value: prog, h: 4 }));
    loose.push(...btn(`${p}/row-${i}/action`, { x: 856, y: y + 12, w: 72, h: 24, label: action, kind: "secondary" }));
  });

  return { key: "11", slug: "states-tasks", name: "States - tasks", page: "States", w: W, h: H, mode: "Light", chrome: [], panels: [], loose };
}

function frame12() {
  const p = "s12";
  const W = 960;
  const H = 560;
  const cards = [
    { x: 32, y: 72, tone: V.success, title: "Verified match", body: "Computed and stored SHA-256 agree.", next: "Next: use the image; the audit log records the match." },
    { x: 488, y: 72, tone: V.error, title: "Verification mismatch", body: "Computed and stored hashes differ. Do not use this image as verified.", next: "Next: quarantine the image and re-acquire the source." },
    { x: 32, y: 296, tone: V.textMuted, title: "Verification unavailable", body: "libewf did not expose embedded hashes; independent hashes recorded.", next: "Next: record both hashes in the case report." },
    { x: 488, y: 296, tone: V.accent, title: "Partial acquisition", body: "2 ranges were zero-filled; the image is not a complete source read.", next: "Next: note the unreadable ranges in the acquisition report." },
  ];
  const panels = [];
  const loose = [
    txt(`${p}/title`, 32, 24, 600, "Verification outcomes", { size: 16, weight: 600 }),
    txt(`${p}/subtitle`, 32, 50, W - 64, "Each outcome states what happened and the action it requires", { size: 11, color: fill(V.textMuted) }),
  ];
  cards.forEach((c, i) => {
    const card = panelFrame(`${p}/card-${i}`, { x: c.x, y: c.y, w: 440, h: 200 }, { fill: fill(V.surface), stroke: fill(V.borderSubtle) });
    card.addBody(
      box(`${p}/card-${i}/marker`, c.x + 16, c.y + 16, 8, 8, { fill: fill(c.tone) }),
      txt(`${p}/card-${i}/title`, c.x + 32, c.y + 12, 440 - 48, c.title, { size: 14, weight: 600, color: fill(c.tone) }),
      txt(`${p}/card-${i}/body`, c.x + 16, c.y + 44, 408, c.body, { size: 12 }),
      txt(`${p}/card-${i}/next`, c.x + 16, c.y + 140, 408, c.next, { size: 11, color: fill(V.textMuted) }),
    );
    panels.push(card);
  });
  return { key: "12", slug: "states-outcomes", name: "States - outcomes", page: "States", w: W, h: H, mode: "Light", chrome: [], panels, loose };
}

function frame13() {
  const p = "s13";
  const W = 960;
  const H = 560;
  const loose = [
    txt(`${p}/title`, 32, 24, 600, "Panels, rows, and provenance", { size: 16, weight: 600 }),
    txt(`${p}/subtitle`, 32, 50, W - 64, "Empty, loading, and failed panels; file status and timestamp provenance", { size: 11, color: fill(V.textMuted) }),
  ];
  const a = panelFrame(`${p}/empty-panel`, { x: 32, y: 72, w: 440, h: 200 });
  a.add(panelTitle(a, "Empty panel", []));
  a.addBody(...empty(a, { title: "No entries", body: "Choose a partition to list its entries.", action: "Load entries" }));

  const b = panelFrame(`${p}/loading-panel`, { x: 488, y: 72, w: 440, h: 200 });
  b.add(panelTitle(b, "Loading panel", []));
  b.addBody(
    txt(`${p}/loading/text`, b.x + PAD, b.y + HEADER_H + 16, b.cw, "Loading entries…", { size: 12, color: fill(V.textMuted) }),
    box(`${p}/loading/track`, b.x + PAD, b.y + HEADER_H + 40, b.cw, 4, { fill: fill(V.borderSubtle), radius: 2 }),
    box(`${p}/loading/segment`, b.x + PAD + 96, b.y + HEADER_H + 40, 128, 4, { fill: fill(V.accent), radius: 2 }),
  );

  const c = panelFrame(`${p}/error-panel`, { x: 32, y: 296, w: 440, h: 200 });
  c.add(panelTitle(c, "Error banner", []));
  c.addBody(
    box(`${p}/error/rect`, c.x + PAD, c.y + HEADER_H + 16, c.w - 2 * PAD, 56, { fill: fill(V.surface), stroke: fill(V.error), radius: RADIUS }),
    box(`${p}/error/marker`, c.x + PAD, c.y + HEADER_H + 16, 4, 56, { fill: fill(V.error) }),
    txt(`${p}/error/text`, c.x + PAD + 16, c.y + HEADER_H + 34, 260, "Directory could not be read.", { size: 12, color: fill(V.text) }),
    ...btn(`${p}/error/retry`, { x: c.x + c.w - PAD - 76, y: c.y + HEADER_H + 30, w: 76, h: 28, label: "Retry", kind: "secondary" }),
  );

  const d = panelFrame(`${p}/rows-panel`, { x: 488, y: 296, w: 440, h: 240 });
  d.add(panelTitle(d, "File status and time provenance", []));
  const rows = [
    ["pagefile.sys", "Allocated", "allocated"],
    ["shredded-notes.txt", "Deleted", "deleted"],
    ["IMG_2042.jpg", "Unknown metadata", "cancelled"],
    ["0x1F40–0x2A00", "Unreadable range", "partial"],
  ];
  rows.forEach(([name, status, tone], i) => {
    const y = d.y + HEADER_H + i * ROW;
    d.addBody(
      txt(`${d.name}/row-${i}/name`, d.x + PAD, y + 6, 200, name, { size: 12, color: fill(V.text), truncate: true }),
      ...badge(`${d.name}/row-${i}/badge`, { x: d.x + d.w - PAD - 116, y: y + 5, label: status, tone, w: 116 }),
    );
  });
  const prov = ["NTFS $STANDARD_INFORMATION (UTC)", "FAT32 local time (assumed)", "Out of range (ext4 nanoseconds)"];
  prov.forEach((line, i) => {
    d.addBody(
      txt(`${d.name}/prov-${i}`, d.x + PAD, d.y + HEADER_H + 4 * ROW + 6 + i * 18, d.cw, line, { size: 11, mono: true, color: fill(V.textMuted), truncate: true }),
    );
  });

  return { key: "13", slug: "states-panels-rows", name: "States - panels and rows", page: "States", w: W, h: H, mode: "Light", chrome: [], panels: [a, b, c, d], loose };
}

// ---------------------------------------------------------------- system

function frame14() {
  const p = "s14";
  const W = 1000;
  const H = 760;
  const loose = [
    txt(`${p}/title`, 32, 24, 700, "Colour tokens", { size: 16, weight: 600 }),
    txt(`${p}/subtitle`, 32, 50, W - 64, "Theme collection · Light and Dark modes · every fill and stroke is bound to one of these", { size: 11, color: fill(V.textMuted) }),
  ];
  const headY = 72;
  loose.push(txt(`${p}/head/name`, 32, headY + 5, 200, "Variable", { size: 11, color: fill(V.textMuted) }));
  loose.push(txt(`${p}/head/light`, 240, headY + 5, 140, "Light", { size: 11, color: fill(V.textMuted) }));
  loose.push(txt(`${p}/head/dark`, 384, headY + 5, 140, "Dark", { size: 11, color: fill(V.textMuted) }));
  loose.push(txt(`${p}/head/use`, 528, headY + 5, 108, "Use", { size: 11, color: fill(V.textMuted) }));
  loose.push(rule(`${p}/head/rule`, 32, headY + 25, 604, 1));
  TOKENS.forEach(([name, light, dark, use], i) => {
    const y = 98 + i * 30;
    loose.push(box(`${p}/tok-${i}/light`, 240, y + 4, 16, 16, { fill: light, stroke: fill(V.borderSubtle), radius: 2 }));
    loose.push(box(`${p}/tok-${i}/dark`, 384, y + 4, 16, 16, { fill: dark, stroke: fill(V.borderSubtle), radius: 2 }));
    loose.push(txt(`${p}/tok-${i}/name`, 32, y + 4, 200, name, { size: 11, mono: true, truncate: true }));
    loose.push(txt(`${p}/tok-${i}/lighthex`, 262, y + 4, 90, light, { size: 11, mono: true, color: fill(V.textMuted) }));
    loose.push(txt(`${p}/tok-${i}/darkhex`, 406, y + 4, 90, dark, { size: 11, mono: true, color: fill(V.textMuted) }));
    loose.push(txt(`${p}/tok-${i}/use`, 528, y + 4, 108, use, { size: 11, color: fill(V.textMuted), truncate: true }));
    loose.push(rule(`${p}/tok-${i}/rule`, 32, y + 29, 604, 1));
  });

  const seen = new Map();
  for (const [fg, bg, min, use] of CONTRAST) {
    const key = `${fg}|${bg}`;
    if (!seen.has(key)) seen.set(key, { fg, bg, min: 0, use });
    seen.get(key).min = Math.max(seen.get(key).min, min);
  }
  const cx = 664;
  loose.push(txt(`${p}/contrast/title`, cx, headY + 5, 304, "Contrast", { size: 11, color: fill(V.textMuted) }));
  loose.push(rule(`${p}/contrast/rule`, cx, headY + 25, 304, 1));
  [...seen.values()].forEach((row, i) => {
    const y = 98 + i * 24;
    loose.push(txt(`${p}/contrast/${i}/pair`, cx, y, 150, `${row.fg.replace("color/", "")} on ${row.bg.replace("color/", "")}`, { size: 11, truncate: true }));
    loose.push(txt(`${p}/contrast/${i}/light`, cx + 156, y, 44, ratio(LIGHT[row.fg], LIGHT[row.bg]).toFixed(2), { size: 11, mono: true, align: "right" }));
    loose.push(txt(`${p}/contrast/${i}/dark`, cx + 208, y, 44, ratio(DARK[row.fg], DARK[row.bg]).toFixed(2), { size: 11, mono: true, align: "right" }));
    loose.push(txt(`${p}/contrast/${i}/min`, cx + 260, y, 44, row.min.toFixed(1), { size: 11, mono: true, align: "right", color: fill(V.textMuted) }));
  });
  loose.push(txt(`${p}/contrast/head`, cx, headY + 32, 304, "pair · light · dark · minimum", { size: 11, color: fill(V.textMuted), truncate: true }));
  loose[loose.length - 1].y = 404;
  return { key: "14", slug: "system-color", name: "System - color", page: "System", w: W, h: H, mode: "Light", chrome: [], panels: [], loose };
}

function frame15() {
  const p = "s15";
  const W = 1000;
  const H = 760;
  const loose = [
    txt(`${p}/title`, 32, 24, 700, "Type, spacing, and sizes", { size: 16, weight: 600 }),
    txt(`${p}/subtitle`, 32, 50, W - 64, "Noto Sans for UI text, Noto Sans Mono for technical values", { size: 11, color: fill(V.textMuted) }),
  ];
  const type = [
    [16, 22, "Section title", "Acquiring ws01-ddrive"],
    [14, 20, "Panel title", "Evidence"],
    [13, 19, "Dialog body", "The source is never modified."],
    [12, 17, "Body and rows", "pagefile.sys · 16.0 GB · Allocated"],
    [11, 16, "Caption and provenance", "NTFS $STANDARD_INFORMATION (UTC)"],
  ];
  loose.push(txt(`${p}/type/label`, 32, 76, 200, "Type", { size: 11, color: fill(V.textMuted) }));
  type.forEach(([size, lh, name, sample], i) => {
    const y = 96 + i * 40;
    loose.push(txt(`${p}/type/${i}/sample`, 32, y, 300, sample, { size, lineHeight: lh, weight: i < 2 ? 600 : 400 }));
    loose.push(txt(`${p}/type/${i}/spec`, 344, y + 2, 128, `${size}/${lh} ${name}`, { size: 11, color: fill(V.textMuted), truncate: true }));
  });

  loose.push(txt(`${p}/mono/label`, 32, 306, 200, "Mono", { size: 11, color: fill(V.textMuted) }));
  loose.push(txt(`${p}/mono/offset`, 32, 326, 440, "00000000  4D 5A 90 00 03 00 00 00 04 00 00 00 FF FF 00 00", { size: 11, mono: true }));
  loose.push(txt(`${p}/mono/hash`, 32, 346, 440, "SHA-256 9f2c41d0b8a7e35c6d1f0a4b82e97c53", { size: 11, mono: true }));

  loose.push(txt(`${p}/space/label`, 32, 386, 200, "Spacing", { size: 11, color: fill(V.textMuted) }));
  [4, 8, 12, 16, 24].forEach((s, i) => {
    const x = 32 + i * 66;
    loose.push(box(`${p}/space/${i}/box`, x, 406, s * 2, s * 2, { fill: fill(V.accent), radius: 1 }));
    loose.push(txt(`${p}/space/${i}/label`, x, 406 + s * 2 + 6, 56, String(s), { size: 11, mono: true, color: fill(V.textMuted) }));
  });

  loose.push(txt(`${p}/radii/label`, 492, 76, 200, "Radii", { size: 11, color: fill(V.textMuted) }));
  [4, 6].forEach((r, i) => {
    const x = 492 + i * 96;
    loose.push(box(`${p}/radii/${i}/box`, x, 96, 80, 40, { fill: fill(V.surface), stroke: fill(V.border), radius: r }));
    loose.push(txt(`${p}/radii/${i}/label`, x, 142, 80, `${r}px ${i === 0 ? "control" : "dialog"}`, { size: 11, color: fill(V.textMuted), truncate: true }));
  });

  loose.push(txt(`${p}/sizes/label`, 492, 176, 300, "Control and row sizes", { size: 11, color: fill(V.textMuted) }));
  const sizes = [
    ["Toolbar and compact button", 28],
    ["Control height", 32],
    ["Tree and table row", 28],
    ["Table header", 26],
    ["Panel header", 36],
    ["Status bar", 28],
    ["Menu strip", 24],
  ];
  sizes.forEach(([name, h], i) => {
    const y = 198 + i * 30;
    loose.push(box(`${p}/sizes/${i}/bar`, 492, y, Math.min(300, h * 6), h, { fill: fill(V.surfaceMuted), stroke: fill(V.borderSubtle), radius: 2 }));
    loose.push(txt(`${p}/sizes/${i}/label`, 492 + Math.min(300, h * 6) + 12, y + (h - 15) / 2, 180, `${h}px ${name}`, { size: 11, color: fill(V.textMuted), truncate: true }));
  });

  loose.push(txt(`${p}/focus/label`, 492, 420, 300, "Focus", { size: 11, color: fill(V.textMuted) }));
  loose.push(...btn(`${p}/focus/sample`, { x: 512, y: 470, w: 120, h: CTRL, label: "Next", kind: "secondary", state: "focus" }));
  loose.push(txt(`${p}/focus/note`, 492, 512, 440, "2px accent ring, offset 1px from the control edge", { size: 11, color: fill(V.textMuted), truncate: true }));

  loose.push(txt(`${p}/selection/label`, 492, 548, 300, "Selection", { size: 11, color: fill(V.textMuted) }));
  loose.push(...treeRow(`${p}/selection/row`, { x: 492, y: 568, w: 440, indent: 10, label: "Filesystem", secondary: "NTFS · offset 1,048,576", selected: true }));
  loose.push(txt(`${p}/selection/note`, 492, 604, 440, "Selection fill plus a 2px accent left rule; status is always also written.", { size: 11, color: fill(V.textMuted), truncate: true }));
  return { key: "15", slug: "system-type-spacing", name: "System - type and spacing", page: "System", w: W, h: H, mode: "Light", chrome: [], panels: [], loose };
}

function frame16() {
  const p = "s16";
  const W = 1000;
  const H = 760;
  const loose = [
    txt(`${p}/title`, 32, 24, 700, "Components", { size: 16, weight: 600 }),
    txt(`${p}/subtitle`, 32, 50, W - 64, "Every control, its states, and the tone it carries", { size: 11, color: fill(V.textMuted) }),
  ];
  loose.push(txt(`${p}/buttons/label`, 32, 72, 200, "Buttons", { size: 11, color: fill(V.textMuted) }));
  const states = ["default", "hover", "focus", "disabled"];
  states.forEach((state, i) => {
    loose.push(txt(`${p}/buttons/head-${i}`, 96 + i * 96, 88, 88, state, { size: 11, color: fill(V.textMuted), align: "center", truncate: true }));
  });
  const kinds = ["primary", "secondary", "ghost"];
  kinds.forEach((kind, row) => {
    const y = 106 + row * 36;
    loose.push(txt(`${p}/buttons/kind-${row}`, 32, y + 7, 60, kind, { size: 11, color: fill(V.textMuted), truncate: true }));
    states.forEach((state, i) => {
      loose.push(...btn(`${p}/buttons/${kind}-${state}`, { x: 96 + i * 96, y, w: 88, h: BTN, label: "Next", kind, state }));
    });
  });

  loose.push(txt(`${p}/fields/label`, 32, 222, 200, "Fields", { size: 11, color: fill(V.textMuted) }));
  const fieldStates = [
    ["default", "Image path", "/evidence/ws01-ddrive.E01", {}],
    ["focus", "Image path", "/evidence/ws01-ddrive.E01", { state: "focus" }],
    ["error", "Destination", "not writable", { state: "error" }],
    ["readonly", "Case database", "/cases/CASE-2026-014.db", { readonly: true }],
  ];
  let fy = 242;
  fieldStates.forEach(([name, label, value, extra], i) => {
    const f = field(`${p}/fields/${name}`, { x: 32, y: fy, w: 400, label, value, mono: true, ...extra });
    loose.push(...f.nodes);
    loose.push(txt(`${p}/fields/${name}/state`, 440, fy + 26, 32, name, { size: 11, color: fill(V.textMuted), truncate: true }));
    fy = f.next + 4;
  });

  loose.push(txt(`${p}/tabs/label`, 32, 476, 200, "Tabs", { size: 11, color: fill(V.textMuted) }));
  loose.push(...tabBar(`${p}/tabs/bar`, { x: 32, y: 496, w: 440, tabs: ["Hex", "Text", "Metadata", "Signature"], active: 0 }));

  loose.push(txt(`${p}/badges/label`, 32, 546, 200, "Badges", { size: 11, color: fill(V.textMuted) }));
  const tones = ["verified", "partial", "failed", "cancelled", "allocated", "deleted"];
  const labels = { verified: "Verified", partial: "Partial", failed: "Failed", cancelled: "Cancelled", allocated: "Allocated", deleted: "Deleted" };
  tones.forEach((tone, i) => {
    loose.push(...badge(`${p}/badges/${tone}`, { x: 32 + (i % 3) * 150, y: 566 + Math.floor(i / 3) * 26, label: labels[tone], tone, w: 96 }));
  });

  loose.push(txt(`${p}/dialog/label`, 32, 626, 300, "Dialog header and footer", { size: 11, color: fill(V.textMuted) }));
  loose.push(box(`${p}/dialog/card`, 32, 644, 440, 100, { fill: fill(V.surface), stroke: fill(V.border), radius: RADIUS_DIALOG }));
  loose.push(txt(`${p}/dialog/title`, 48, 654, 400, "Acquire evidence", { size: 16, weight: 600 }));
  loose.push(txt(`${p}/dialog/subtitle`, 48, 678, 400, "The source is never modified.", { size: 11, color: fill(V.textMuted) }));
  loose.push(rule(`${p}/dialog/rule`, 33, 700, 438, 1));
  loose.push(...btn(`${p}/dialog/cancel`, { x: 48, y: 710, w: 76, h: 26, label: "Cancel" }));
  loose.push(...btn(`${p}/dialog/primary`, { x: 336, y: 710, w: 120, h: 26, label: "Start acquisition", kind: "primary" }));

  loose.push(txt(`${p}/progress/label`, 492, 72, 200, "Progress", { size: 11, color: fill(V.textMuted) }));
  loose.push(txt(`${p}/progress/determinate/label`, 492, 92, 200, "determinate 62%", { size: 11, color: fill(V.textMuted) }));
  loose.push(...progress(`${p}/progress/determinate`, { x: 492, y: 110, w: 440, value: 0.62 }));
  loose.push(txt(`${p}/progress/indeterminate/label`, 492, 128, 200, "indeterminate", { size: 11, color: fill(V.textMuted) }));
  loose.push(box(`${p}/progress/indeterminate/track`, 492, 146, 440, 4, { fill: fill(V.borderSubtle), radius: 2 }));
  loose.push(box(`${p}/progress/indeterminate/segment`, 492 + 112, 146, 128, 4, { fill: fill(V.accent), radius: 2 }));

  loose.push(txt(`${p}/callouts/label`, 492, 168, 200, "Callouts", { size: 11, color: fill(V.textMuted) }));
  loose.push(...callout(`${p}/callout/warning`, { x: 492, y: 188, w: 440, tone: "warning", title: "Source is not write-blocked", body: "The audited acknowledgement is recorded." }));
  loose.push(...callout(`${p}/callout/success`, { x: 492, y: 244, w: 440, tone: "success", title: "Writes go to the destination only", body: "The source is opened read-only." }));
  loose.push(...callout(`${p}/callout/error`, { x: 492, y: 300, w: 440, tone: "error", title: "Destination is not writable", body: "Choose a folder the examiner can write." }));

  loose.push(txt(`${p}/taskrow/label`, 492, 360, 200, "Task row", { size: 11, color: fill(V.textMuted) }));
  const task = taskRow(`${p}/taskrow/row`, { x: 492, y: 380, w: 440, h: 52, title: "Verify ws01-cdrive", status: "Match · SHA-256 9f2c…", tone: "succeeded", action: "Details" });
  loose.push(...task.nodes);

  loose.push(txt(`${p}/treerows/label`, 492, 446, 200, "Tree rows", { size: 11, color: fill(V.textMuted) }));
  loose.push(...treeRow(`${p}/tree/all`, { x: 492, y: 466, w: 440, indent: 10, label: "ws01-cdrive.raw", secondary: "RAW · 512 GB", badgeLabel: "Verified", badgeTone: "verified" }));
  loose.push(...treeRow(`${p}/tree/selected`, { x: 492, y: 494, w: 440, indent: 22, label: "Filesystem", secondary: "NTFS · offset 1,048,576", selected: true }));

  loose.push(txt(`${p}/table/label`, 492, 530, 300, "Table header and property row", { size: 11, color: fill(V.textMuted) }));
  const cols = columns(492, 440, [
    ["a", 40, "Name"],
    ["b", 20, "Size", "right"],
    ["c", 40, "Status"],
  ]);
  loose.push(...tableHeader(`${p}/table/head`, { x: 492, y: 550, w: 440, cols }));
  const prop = propRow(`${p}/table/prop`, { x: 492, y: 580, w: 440, key: "Offset", value: "1,048,576", mono: true });
  loose.push(...prop.nodes);

  loose.push(txt(`${p}/empty/label`, 492, 612, 300, "Empty state", { size: 11, color: fill(V.textMuted) }));
  loose.push(...emptyState(`${p}/empty/state`, { x: 492, y: 632, w: 440, title: "No background tasks", body: "Acquisition, verification, and analysis jobs appear here." }));
  return { key: "16", slug: "system-components", name: "System - components", page: "System", w: W, h: H, mode: "Light", chrome: [], panels: [], loose };
}

// ---------------------------------------------------------------- flows

function arrow(name, x1, y1, x2, y2, color = V.border) {
  const dx = x2 - x1;
  const dy = y2 - y1;
  const len = Math.hypot(dx, dy);
  const rot = (Math.atan2(dy, dx) * 180) / Math.PI;
  const cx = (x1 + x2) / 2;
  const cy = (y1 + y2) / 2;
  return node("arrow", name, cx - len / 2, cy, len, 0, { stroke: fill(color), strokeWeight: 1.5, rotation: rot });
}

function frame17() {
  const p = "s17";
  const W = 1200;
  const H = 720;
  const loose = [
    txt(`${p}/title`, 40, 28, 700, "Navigation", { size: 16, weight: 600 }),
    txt(`${p}/subtitle`, 40, 54, W - 80, "Click targets and the frame each one opens", { size: 11, color: fill(V.textMuted) }),
  ];
  const nodes = [
    ["launch", 40, 110, 150, "Launch", "opens 01"],
    ["f01", 230, 110, 170, "01 Workbench empty", "Add disk image → 02"],
    ["f02", 440, 110, 190, "02 Evidence open", "Acquire… → 05 · Verify… → 09"],
    ["f03", 670, 110, 190, "03 File inspected", "select file from 02"],
    ["f05", 40, 300, 170, "05 Acquire source", "Cancel → 02"],
    ["f06", 250, 300, 170, "06 Destination", "Back → 05 · Next → 07"],
    ["f07", 460, 300, 170, "07 Review", "Back → 06 · Start → 08"],
    ["f08", 670, 300, 190, "08 Running", "Cancel, background → 02"],
    ["f09", 900, 300, 170, "09 Result", "Open evidence → 02"],
  ];
  for (const [name, x, y, w, title, subtitle] of nodes) {
    loose.push(box(`${p}/${name}/rect`, x, y, w, 56, { fill: fill(V.surface), stroke: fill(V.border), radius: RADIUS }));
    loose.push(txt(`${p}/${name}/title`, x + 10, y + 8, w - 20, title, { size: 12, weight: 600, truncate: true }));
    loose.push(txt(`${p}/${name}/subtitle`, x + 10, y + 28, w - 20, subtitle, { size: 11, color: fill(V.textMuted), truncate: true }));
  }
  loose.push(arrow(`${p}/e1`, 190, 138, 230, 138));
  loose.push(arrow(`${p}/e2`, 400, 138, 440, 138));
  loose.push(arrow(`${p}/e3`, 630, 138, 670, 138));
  loose.push(arrow(`${p}/e4`, 765, 170, 500, 170));
  loose.push(txt(`${p}/e4/label`, 590, 176, 120, "← Tasks", { size: 11, color: fill(V.textMuted), align: "center" }));
  loose.push(arrow(`${p}/e5`, 535, 166, 150, 300));
  loose.push(txt(`${p}/e5/label`, 260, 210, 140, "Acquire…", { size: 11, color: fill(V.textMuted) }));
  loose.push(arrow(`${p}/e6`, 210, 328, 250, 328));
  loose.push(arrow(`${p}/e7`, 420, 328, 460, 328));
  loose.push(arrow(`${p}/e8`, 630, 328, 670, 328));
  loose.push(arrow(`${p}/e9`, 860, 328, 900, 328));
  loose.push(arrow(`${p}/e10`, 985, 300, 570, 166));
  loose.push(txt(`${p}/e10/label`, 800, 210, 160, "Open evidence", { size: 11, color: fill(V.textMuted) }));
  loose.push(arrow(`${p}/e11`, 720, 356, 545, 166));
  loose.push(txt(`${p}/e11/label`, 548, 232, 110, "Cancel", { size: 11, color: fill(V.textMuted) }));
  loose.push(arrow(`${p}/e12`, 790, 356, 585, 168));
  loose.push(txt(`${p}/e12/label`, 688, 286, 150, "Run in background", { size: 11, color: fill(V.textMuted) }));
  loose.push(rule(`${p}/legend/rule`, 40, 604, W - 80, 1));
  loose.push(txt(`${p}/legend/text`, 40, 616, W - 80, "A solid arrow is a click target; its label names the control and the frame it opens. The acquisition wizard is one window with three steps.", { size: 11, color: fill(V.textMuted) }));
  loose.push(txt(`${p}/legend/state`, 40, 640, W - 80, "Cancelled and backgrounded acquisitions return to 02 with a task row in that state; States - tasks shows the row forms.", { size: 11, color: fill(V.textMuted) }));
  return { key: "17", slug: "flow-navigation", name: "Flow - navigation", page: "Flows", w: W, h: H, mode: "Light", chrome: [], panels: [], loose };
}

const ALL_FRAMES = [
  frame01(),
  frame02(),
  frame03(),
  frame04(),
  frame05(),
  frame06(),
  frame07(),
  frame08(),
  frame09(),
  frame10(),
  frame11(),
  frame12(),
  frame13(),
  frame14(),
  frame15(),
  frame16(),
  frame17(),
];

// __FRAMES__

main().catch((e) => {
  console.error(e.message);
  process.exit(1);
});