/* miharashi 内蔵キーパッド（テンキーと英数字キーボード）
 *
 * ページとは別のスクリプト空間（isolated world）で動き、見た目は Shadow DOM に
 * 閉じ込めるので、HMI 側の変数や CSS とは干渉しない。
 * MH_MODE は keypad.c が "auto" か "always" を前置きして渡す。
 */
(() => {
  "use strict";

  const TOUCH_WINDOW_MS = 1000; // タッチの後、この時間内に移ったフォーカスをタッチ由来とみなす
  const GAP = 8;

  const CSS = `
    /* Shadow DOM 内の !important は、HMI 側の CSS（!important を含む）より優先される */
    :host { all: initial !important; display: block !important; position: fixed !important;
      left: var(--mh-x, 0) !important; top: var(--mh-y, 0) !important; z-index: 2147483647 !important; }
    .pad { display: grid; grid-auto-rows: 64px; gap: 8px; box-sizing: border-box;
      padding: 12px; border-radius: 14px; background: #20262e; border: 1px solid #4a5563;
      box-shadow: 0 8px 28px rgba(0, 0, 0, .5);
      user-select: none; -webkit-user-select: none; touch-action: none; }
    .pad.number { grid-template-columns: repeat(4, 76px); }
    .pad.text { grid-template-columns: repeat(20, 1fr); grid-auto-rows: 56px; column-gap: 6px;
      width: min(800px, 100vw - 16px); }
    @media (max-height: 420px) { .pad.number { grid-auto-rows: 52px; gap: 6px; padding: 8px; } }
    @media (max-height: 520px) { .pad.text { grid-auto-rows: 46px; row-gap: 6px; padding: 8px; } }
    .key { display: flex; align-items: center; justify-content: center; border-radius: 10px;
      background: #3a4450; color: #fff; font: 600 26px system-ui, sans-serif; cursor: default; }
    .key.word { font-size: 17px; background: #2d3540; }
    .key[data-key="shift"], .key[data-key="back"] { font-size: 26px; }
    .key.enter { background: #1f6fd6; }
    .key.on { background: #dfe5ec; color: #14181d; }
    .key.down { background: #6b7a8c; }
    .key.enter.down { background: #4d94ee; }
    .key.disabled { opacity: .3; }
  `;

  // [動作または文字, 表示, クラス]
  const NUMBER_KEYS = [
    ["7", "7"], ["8", "8"], ["9", "9"], ["back", "⌫"],
    ["4", "4"], ["5", "5"], ["6", "6"], ["clear", "クリア", "word"],
    ["1", "1"], ["2", "2"], ["3", "3"], ["sign", "±"],
    ["0", "0"], [".", "."], ["close", "閉じる", "word"], ["enter", "確定", "word enter"],
  ];

  const LETTERS = ["1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"];
  const SYMBOLS = ["1234567890", "@#$%&*-+=_", "()[]{}/\\|", "'\":;!?~"];
  const MORE_SYMBOLS = "`^<>€£¥"; // 記号の 4 段目。シフトで切り替える
  const REPEAT_DELAY_MS = 500, REPEAT_MS = 70;

  let kind = null;        // 表示中のキーの種類
  let symbols = false;
  let shift = 0;          // 0: なし、1: 次の 1 文字だけ、2: 固定
  let repeat = 0;
  let host = null;
  let pad = null;
  let target = null;      // 入力中の欄
  let selectOnTap = null; // 触れて開いた直後の欄。指を離したら全選択し、次の入力で置き換える
  let lastTouch = -Infinity;
  let lastPointer = -Infinity;
  let watch = 0;

  // 欄に合うキーの種類を返す。対象外なら null
  function kindOf(el) {
    return numericKind(el) || textKind(el);
  }

  function textKind(el) {
    if (!(el instanceof HTMLElement) || (el.getAttribute("inputmode") || "").toLowerCase() === "none") return null;
    const multiline = el instanceof HTMLTextAreaElement;
    if (multiline || el instanceof HTMLInputElement) {
      if (el.disabled || el.readOnly) return null;
      if (!multiline && !["text", "search", "password", "email", "url"].includes(el.type)) return null;
    } else if (!el.isContentEditable) return null;
    const hint = (el.getAttribute("inputmode") || el.type || "").toLowerCase();
    return { text: true, multiline: !(el instanceof HTMLInputElement),
      extra: hint === "email" ? "@" : hint === "url" ? "/" : "," };
  }

  function numericKind(el) {
    if (!(el instanceof HTMLInputElement) || el.disabled || el.readOnly) return null;
    const mode = (el.getAttribute("inputmode") || "").toLowerCase();
    if (mode === "none") return null;
    const number = el.type === "number";
    const text = ["text", "search", "password", "tel"].includes(el.type);
    if (!number && !(text && (["numeric", "decimal", "tel"].includes(mode) || (!mode && el.type === "tel"))))
      return null;
    const tel = !number && (mode === "tel" || (!mode && el.type === "tel"));
    const min = el.getAttribute("min");
    return {
      dot: !tel && mode !== "numeric",
      sign: !tel && !(min !== null && min !== "" && Number(min) >= 0),
    };
  }

  function build() {
    host = document.createElement("div");
    host.setAttribute("popover", "manual");
    host.setAttribute("aria-hidden", "true");
    const root = host.attachShadow({ mode: "closed" });
    // <style> と違い、HMI の CSP（style-src）に止められない
    const sheet = new CSSStyleSheet();
    sheet.replaceSync(CSS);
    root.adoptedStyleSheets = [sheet];
    pad = document.createElement("div");
    root.append(pad);

    // キーを触っても入力欄のフォーカスを失わないように、既定の動作を止める。
    // HMI 側の「外側を触ったら閉じる」などの処理にも伝えない。
    const swallow = (e) => { e.preventDefault(); e.stopPropagation(); };
    for (const type of ["pointerup", "mousedown", "mouseup", "click", "dblclick", "contextmenu", "touchmove", "touchend"])
      root.addEventListener(type, swallow, { passive: false });
    root.addEventListener("pointerdown", (e) => {
      swallow(e);
      lastPointer = performance.now();
      if (e.button === 0) press(e.target);
    });
    root.addEventListener("touchstart", (e) => {
      swallow(e);
      if (performance.now() - lastPointer > 300) press(e.target);
    }, { passive: false });
  }

  function addKey(id, label, cls, span, start) {
    const key = document.createElement("div");
    key.className = "key " + (cls || "");
    key.dataset.key = id;
    key.textContent = label;
    if (span) key.style.gridColumn = (start ? start + " / " : "") + "span " + span;
    pad.append(key);
  }

  function render() {
    pad.replaceChildren();
    pad.className = "pad " + (kind.text ? "text" : "number");
    if (!kind.text) {
      for (const [id, label, cls] of NUMBER_KEYS)
        addKey(id, label, (cls || "") + ((id === "." && !kind.dot) || (id === "sign" && !kind.sign) ? " disabled" : ""));
      return;
    }
    const rows = symbols ? [...SYMBOLS] : [...LETTERS];
    if (symbols && shift) rows[3] = MORE_SYMBOLS;
    const label = (c) => (!symbols && shift ? c.toUpperCase() : c);
    rows.forEach((row, i) => {
      if (i === 3) addKey("shift", shift === 2 ? "⇪" : "⇧", shift ? "on" : "word", 3);
      [...row].forEach((c, j) => addKey(label(c), label(c), "", 2, i === 2 && j === 0 ? 2 : 0));
      if (i === 3) addKey("back", "⌫", "word", 3);
    });
    addKey("symbols", symbols ? "abc" : "記号", "word", 3);
    addKey(kind.extra, kind.extra, "", 2);
    addKey(" ", "空白", "word", 6);
    addKey(".", ".", "", 2);
    addKey("close", "閉じる", "word", 3);
    addKey("enter", kind.multiline ? "改行" : "確定", "word enter", 4);
  }

  function stopRepeat() {
    clearTimeout(repeat);
    repeat = 0;
  }

  function press(node) {
    const key = node.closest && node.closest(".key");
    if (!key || key.classList.contains("disabled")) return;
    key.classList.add("down");
    setTimeout(() => key.classList.remove("down"), 120);
    if (!target || !target.isConnected) { close(); return; }
    selectOnTap = null;
    if (target.getRootNode().activeElement !== target) target.focus({ preventScroll: true });
    act(key.dataset.key);
    stopRepeat();
    if (key.dataset.key === "back" && target) {
      // 押し続けると続けて消す
      const again = () => {
        if (!target || !target.isConnected) return;
        erase();
        repeat = setTimeout(again, REPEAT_MS);
      };
      repeat = setTimeout(again, REPEAT_DELAY_MS);
    }
  }

  // execCommand は利用者の入力と同じ扱いになり、input / change イベントと maxlength が正しく働く
  const type = (text) => document.execCommand("insertText", false, text);
  const erase = () => document.execCommand("delete");

  function act(key) {
    const el = target;
    switch (key) {
      case "back": erase(); return;
      case "clear": el.select(); erase(); return;
      case "sign": toggleSign(el); return;
      case "close": el.blur(); close(); return;
      case "enter": enter(el); return;
      case "shift": shift = (shift + 1) % 3; render(); return;
      case "symbols": symbols = !symbols; shift = 0; render(); return;
      case ".":
        if (!kind.text && el.type !== "number" && el.value.includes(".") && !selectionCovers(el, ".")) return;
        type(".");
        return;
      default:
        type(key);
        if (shift === 1) { shift = 0; render(); }
    }
  }

  function selectionCovers(el, text) {
    return el.value.slice(el.selectionStart, el.selectionEnd).includes(text);
  }

  function toggleSign(el) {
    const value = el.value;
    if (!value) {
      // type=number は「-」だけの途中状態を空として返すので、重ねて入れない
      if (!el.validity.badInput) type("-");
      return;
    }
    el.select();
    type(value.startsWith("-") ? value.slice(1) || "0" : "-" + value);
  }

  // Enter キーと同じ順序: keydown を HMI に知らせ、止められなければフォームを送信する
  function enter(el) {
    const init = { key: "Enter", code: "Enter", keyCode: 13, which: 13, bubbles: true, cancelable: true, composed: true };
    const go = el.dispatchEvent(new KeyboardEvent("keydown", init));
    if (go && kind.multiline) document.execCommand(el instanceof HTMLTextAreaElement ? "insertLineBreak" : "insertParagraph");
    el.dispatchEvent(new KeyboardEvent("keyup", init));
    if (kind.multiline) return;
    const form = el.form;
    el.blur(); // ここで change イベントが出る
    close();
    if (!go || !form || !form.isConnected) return;
    const button = [...form.elements].find((e) => e.type === "submit" || e.type === "image");
    if (button) button.click();
    else form.requestSubmit();
  }

  function open(el, newKind) {
    if (!host) build();
    target = el;
    kind = newKind;
    symbols = false;
    shift = 0;
    render();
    // モーダルダイアログの外側は操作できなくなるので、その中に置く
    const parent = el.closest("dialog:modal") || document.body || document.documentElement;
    if (host.parentNode !== parent) parent.append(host);
    if (!host.matches(":popover-open")) host.showPopover();
    place();
    clearInterval(watch);
    // 画面の切り替えで欄が消えたとき、フォーカスのイベントが来なくても閉じる
    watch = setInterval(() => {
      if (!target || !target.isConnected || !target.getClientRects().length) close();
      else place();
    }, 250);
  }

  function close() {
    clearInterval(watch);
    stopRepeat();
    target = null;
    selectOnTap = null;
    if (host && host.isConnected) {
      if (host.matches(":popover-open")) host.hidePopover();
      host.remove();
    }
  }

  // 欄の下、上、右、左の順に、欄を隠さず画面に収まる場所を探す
  function place() {
    const r = target.getBoundingClientRect();
    const w = pad.offsetWidth, h = pad.offsetHeight;
    const W = document.documentElement.clientWidth || innerWidth, H = innerHeight;
    const clamp = (v, max) => Math.max(GAP, Math.min(v, max - GAP));
    const x = clamp(r.left, W - w), y = clamp(r.top, H - h);
    const spots = [
      [x, r.bottom + GAP], [x, r.top - GAP - h], [r.right + GAP, y], [r.left - GAP - w, y],
    ];
    const fits = ([a, b]) => a >= 0 && b >= 0 && a + w <= W && b + h <= H;
    let spot = spots.find(fits);
    if (!spot) {
      // どこにも収まらない小さな画面では下端に置き、欄を上へ送る
      spot = [x, Math.max(0, H - h)];
      if (r.bottom > spot[1] || r.top < 0) target.scrollIntoView({ block: "start" });
    }
    host.style.setProperty("--mh-x", spot[0] + "px");
    host.style.setProperty("--mh-y", spot[1] + "px");
  }

  const origin = (e) => e.composedPath()[0];
  const touched = () => performance.now() - lastTouch < TOUCH_WINDOW_MS;

  function consider(el) {
    const next = kindOf(el);
    if (!next) { if (target && el !== target) close(); return; }
    if (MH_MODE !== "always" && !touched()) { if (target && el !== target) close(); return; }
    if (target === el) return;
    // 数値は丸ごと入れ直すことが多いので置き換え、文字は続きから直せるようにする
    selectOnTap = next.text ? null : el;
    open(el, next);
  }

  const noteTouch = (e) => { if (e.type === "touchstart" || e.pointerType === "touch") lastTouch = performance.now(); };
  addEventListener("pointerdown", noteTouch, true);
  addEventListener("touchstart", noteTouch, { capture: true, passive: true });

  for (const type of ["pointerup", "pointercancel", "touchend", "touchcancel", "mouseup"])
    addEventListener(type, stopRepeat, { capture: true, passive: true });

  addEventListener("focusin", (e) => consider(origin(e)), true);
  addEventListener("focusout", (e) => {
    if (origin(e) === target) setTimeout(() => {
      if (target && target.getRootNode().activeElement !== target) close();
    });
  }, true);
  addEventListener("click", (e) => {
    const el = origin(e);
    // 「閉じる」の後など、フォーカスが残っている欄に触れ直したとき
    if (!target && el instanceof Element && el.getRootNode().activeElement === el) consider(el);
    if (selectOnTap && el === selectOnTap) el.select();
    selectOnTap = null;
  }, true);
  addEventListener("resize", () => { if (target) place(); });
})();
