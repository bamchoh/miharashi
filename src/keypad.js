/* miharashi 内蔵キーパッド（テンキー）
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
    .pad { display: grid; grid-template-columns: repeat(4, 76px); grid-auto-rows: 64px; gap: 8px;
      padding: 12px; border-radius: 14px; background: #20262e; border: 1px solid #4a5563;
      box-shadow: 0 8px 28px rgba(0, 0, 0, .5);
      user-select: none; -webkit-user-select: none; touch-action: none; }
    @media (max-height: 420px) { .pad { grid-auto-rows: 52px; gap: 6px; padding: 8px; } }
    .key { display: flex; align-items: center; justify-content: center; border-radius: 10px;
      background: #3a4450; color: #fff; font: 600 26px system-ui, sans-serif; cursor: default; }
    .key.word { font-size: 17px; background: #2d3540; }
    .key.enter { background: #1f6fd6; }
    .key.down { background: #6b7a8c; }
    .key.enter.down { background: #4d94ee; }
    .key.disabled { opacity: .3; }
  `;

  const KEYS = [
    ["7", "7"], ["8", "8"], ["9", "9"], ["back", "⌫"],
    ["4", "4"], ["5", "5"], ["6", "6"], ["clear", "クリア", "word"],
    ["1", "1"], ["2", "2"], ["3", "3"], ["sign", "±"],
    ["0", "0"], [".", "."], ["close", "閉じる", "word"], ["enter", "確定", "word enter"],
  ];

  let host = null;
  let pad = null;
  let target = null;      // 入力中の欄
  let selectOnTap = null; // 触れて開いた直後の欄。指を離したら全選択し、次の入力で置き換える
  let lastTouch = -Infinity;
  let lastPointer = -Infinity;
  let watch = 0;

  // 数値を入れる欄なら、使えるキーを返す。対象外なら null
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
    pad.className = "pad";
    for (const [id, label, cls] of KEYS) {
      const key = document.createElement("div");
      key.className = "key " + (cls || "");
      key.dataset.key = id;
      key.textContent = label;
      pad.append(key);
    }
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

  function press(node) {
    const key = node.closest && node.closest(".key");
    if (!key || key.classList.contains("disabled")) return;
    key.classList.add("down");
    setTimeout(() => key.classList.remove("down"), 120);
    if (!target || !target.isConnected) { close(); return; }
    selectOnTap = null;
    if (target.getRootNode().activeElement !== target) target.focus({ preventScroll: true });
    act(key.dataset.key);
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
      case ".":
        if (el.type !== "number" && el.value.includes(".") && !selectionCovers(el, ".")) return;
        type(".");
        return;
      default: type(key);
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
    el.dispatchEvent(new KeyboardEvent("keyup", init));
    const form = el.form;
    el.blur(); // ここで change イベントが出る
    close();
    if (!go || !form || !form.isConnected) return;
    const button = [...form.elements].find((e) => e.type === "submit" || e.type === "image");
    if (button) button.click();
    else form.requestSubmit();
  }

  function open(el, kind) {
    if (!host) build();
    target = el;
    for (const [id, on] of [[".", kind.dot], ["sign", kind.sign]])
      pad.querySelector(`[data-key="${id}"]`).classList.toggle("disabled", !on);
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
    const kind = numericKind(el);
    if (!kind) { if (target && el !== target) close(); return; }
    if (MH_MODE !== "always" && !touched()) { if (target && el !== target) close(); return; }
    if (target === el) return;
    selectOnTap = el;
    open(el, kind);
  }

  const noteTouch = (e) => { if (e.type === "touchstart" || e.pointerType === "touch") lastTouch = performance.now(); };
  addEventListener("pointerdown", noteTouch, true);
  addEventListener("touchstart", noteTouch, { capture: true, passive: true });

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
