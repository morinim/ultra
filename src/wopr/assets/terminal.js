/**
 *  \file
 *  \remark This file is part of ULTRA.
 *
 *  \copyright Copyright (C) 2026 EOS di Manlio Morini.
 *
 *  \license
 *  This Source Code Form is subject to the terms of the Mozilla Public
 *  License, v. 2.0. If a copy of the MPL was not distributed with this file,
 *  You can obtain one at http://mozilla.org/MPL/2.0/
 */

function createTerminal(cfg) {
  const { saved, h, saveState, isEditableTarget } = cfg;
  const CIPHER_LEN = 10;
  const CIPHER_TARGET = "CPE1704TKS";
  const CIPHER_CHARS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

  function makeCipherOrder() {
    const order = Array.from({ length: CIPHER_LEN }, (_, i) => i);
    for (let i = order.length - 1; i > 0; --i) {
      const j = Math.floor(Math.random() * (i + 1));
      [order[i], order[j]] = [order[j], order[i]];
    }
    return order;
  }

  const savedCipher = saved.cipher && Array.isArray(saved.cipher.order) && saved.cipher.order.length === CIPHER_LEN &&
    Array.isArray(saved.cipher.locked) && saved.cipher.locked.length === CIPHER_LEN
    ? {
        order: saved.cipher.order.slice(),
        locked: saved.cipher.locked.slice(),
        wasActive: Boolean(saved.cipher.wasActive),
        accepted: Boolean(saved.cipher.accepted),
        pending: Boolean(saved.cipher.pending)
      }
    : { order: makeCipherOrder(), locked: Array(CIPHER_LEN).fill(null), wasActive: false, accepted: false, pending: false };

  const savedThemeMsg = saved.themeMsg && typeof saved.themeMsg.text === "string" &&
    typeof saved.themeMsg.until === "number" && saved.themeMsg.until > Date.now()
    ? { text: saved.themeMsg.text, until: saved.themeMsg.until }
    : null;

  const savedConsole = saved.console && typeof saved.console === "object"
    ? {
        open: Boolean(saved.console.open),
        loggedIn: Boolean(saved.console.loggedIn),
        lines: Array.isArray(saved.console.lines) ? saved.console.lines.slice(-60).map(String) : [],
        ttt: saved.console.ttt && Array.isArray(saved.console.ttt.board) && saved.console.ttt.board.length === 9
          ? { board: saved.console.ttt.board.slice(), awaitingMode: false }
          : { board: null, awaitingMode: Boolean(saved.console.ttt && saved.console.ttt.awaitingMode) }
      }
    : { open: false, loggedIn: false, lines: [], ttt: { board: null, awaitingMode: false } };

  const state = {
    terminal: Boolean(saved.terminal),
    themeMsg: savedThemeMsg,
    console: savedConsole
  };

  function snapshot() {
    return {
      terminal: state.terminal,
      cipher: savedCipher,
      themeMsg: state.themeMsg && state.themeMsg.until > Date.now() ? state.themeMsg : null,
      console: {
        open: Boolean(state.console.open),
        loggedIn: Boolean(state.console.loggedIn),
        lines: state.console.lines.slice(-60),
        ttt: state.console.ttt
      }
    };
  }

  let cipherTimer = null;
  let cipherWrap = null;
  let cipherSlots = [];
  let showThemeMessage = () => {};

  function randomCipherChar() {
    return CIPHER_CHARS[Math.floor(Math.random() * CIPHER_CHARS.length)];
  }

  function stopCipherTimer() {
    if (cipherTimer) {
      clearInterval(cipherTimer);
      cipherTimer = null;
    }
  }

  function tickCipher() {
    for (let i = 0; i < CIPHER_LEN; ++i) {
      const slot = cipherSlots[i];
      if (!slot) continue;
      const fixed = savedCipher.locked[i];
      if (fixed !== null) {
        slot.textContent = fixed;
        slot.classList.add("locked");
      } else {
        slot.textContent = randomCipherChar();
        slot.classList.remove("locked");
      }
    }
  }

  function syncCipher() {
    if (!cipherWrap) return;
    const visible = Boolean(state.terminal);
    cipherWrap.hidden = !visible;
    if (!visible) {
      stopCipherTimer();
      return;
    }
    tickCipher();
    if (savedCipher.locked.every((c) => c !== null)) {
      stopCipherTimer();
      return;
    }
    if (!cipherTimer) cipherTimer = setInterval(tickCipher, 50);
  }

  function initCipher(controls) {
    cipherWrap = null;
    stopCipherTimer();
    if (!cfg.getCipherState) return;
    const cs = cfg.getCipherState();
    if (!cs || !cs.active) {
      if (savedCipher.wasActive && !savedCipher.accepted && state.terminal)
        savedCipher.pending = true;
      savedCipher.locked = Array(CIPHER_LEN).fill(null);
      savedCipher.wasActive = false;
      savedCipher.accepted = false;
      showPendingCompletion();
      return;
    }

    const ratio = Number.isFinite(cs.progress) ? Math.max(0, Math.min(1, cs.progress)) : 0;
    const targetLocked = Math.floor(ratio * CIPHER_LEN);
    for (let k = 0; k < CIPHER_LEN; ++k) {
      const idx = savedCipher.order[k];
      savedCipher.locked[idx] = k < targetLocked ? CIPHER_TARGET[idx] : null;
    }

    savedCipher.wasActive = true;
    if (targetLocked >= CIPHER_LEN) {
      if (!savedCipher.accepted && state.terminal) savedCipher.pending = true;
      savedCipher.accepted = true;
    } else {
      savedCipher.accepted = false;
    }
    showPendingCompletion();

    cipherWrap = h("span", { className: "wopr-cipher", "aria-hidden": "true" });
    cipherSlots = [];
    for (let i = 0; i < CIPHER_LEN; ++i) {
      const slot = h("span");
      cipherSlots.push(slot);
      cipherWrap.appendChild(slot);
    }
    controls.appendChild(cipherWrap);
    syncCipher();
  }

  function showPendingCompletion() {
    if (!savedCipher.pending || !state.terminal || state.themeMsg) return;
    savedCipher.pending = false;
    showThemeMessage("LAUNCH CODE ACCEPTED", 4000);
  }

  function prefersReducedMotion() {
    return typeof window.matchMedia === "function" &&
      window.matchMedia("(prefers-reduced-motion: reduce)").matches;
  }

  let consoleEl = null;
  let consoleTitleEl = null;
  let consolePromptEl = null;
  let consoleLogEl = null;
  let consoleInputEl = null;
  let consoleTimer = null;
  let keyBuffer = "";
  const cmdHistory = [];
  let historyIdx = 0;

  function stopConsoleTimer() {
    if (consoleTimer) {
      clearInterval(consoleTimer);
      consoleTimer = null;
    }
  }

  function appendConsoleLines(text) {
    for (const line of String(text).split("\n")) {
      state.console.lines.push(line);
    }
    if (state.console.lines.length > 60) {
      state.console.lines = state.console.lines.slice(-60);
    }
    if (consoleLogEl) {
      consoleLogEl.textContent = state.console.lines.join("\n");
      if ("scrollHeight" in consoleLogEl) consoleLogEl.scrollTop = consoleLogEl.scrollHeight;
    }
    saveState();
  }

  const TTT_LINES = [
    [0, 1, 2], [3, 4, 5], [6, 7, 8],
    [0, 3, 6], [1, 4, 7], [2, 5, 8],
    [0, 4, 8], [2, 4, 6]
  ];

  function tttWinner(b) {
    for (const [a, c, d] of TTT_LINES) {
      if (b[a] !== " " && b[a] === b[c] && b[a] === b[d]) return b[a];
    }
    return null;
  }

  function tttMinimax(b, turn) {
    const w = tttWinner(b);
    if (w === "O") return 1;
    if (w === "X") return -1;
    if (b.every((c) => c !== " ")) return 0;
    let best = turn === "O" ? -2 : 2;
    const next = turn === "O" ? "X" : "O";
    for (let i = 0; i < 9; ++i) {
      if (b[i] !== " ") continue;
      b[i] = turn;
      const score = tttMinimax(b, next);
      b[i] = " ";
      best = turn === "O" ? Math.max(best, score) : Math.min(best, score);
    }
    return best;
  }

  function tttBestMove(b, turn) {
    let bestScore = turn === "O" ? -2 : 2;
    let move = -1;
    const next = turn === "O" ? "X" : "O";
    for (let i = 0; i < 9; ++i) {
      if (b[i] !== " ") continue;
      b[i] = turn;
      const score = tttMinimax(b, next);
      b[i] = " ";
      if ((turn === "O" && score > bestScore) || (turn === "X" && score < bestScore)) {
        bestScore = score;
        move = i;
      }
    }
    return move;
  }

  function formatTttBoard(b) {
    const cell = (i) => (b[i] === " " ? String(i + 1) : b[i]);
    return [
      ` ${cell(0)} | ${cell(1)} | ${cell(2)} `,
      "---+---+---",
      ` ${cell(3)} | ${cell(4)} | ${cell(5)} `,
      "---+---+---",
      ` ${cell(6)} | ${cell(7)} | ${cell(8)} `
    ].join("\n");
  }

  function startTttOnePlayer() {
    stopConsoleTimer();
    const board = Array(9).fill(" ");
    state.console.ttt = { board, awaitingMode: false };
    appendConsoleLines(
      "TIC-TAC-TOE (YOU: X, WOPR: O) — ENTER 1-9 OR 'QUIT':\n" + formatTttBoard(board)
    );
  }

  function startTttZeroPlayers() {
    stopConsoleTimer();
    state.console.ttt = { board: null, awaitingMode: false };
    const frames = [
      "SIMULATING 0-PLAYER TIC-TAC-TOE...",
      formatTttBoard(["X", "O", "X", "X", "O", "O", "O", "X", "X"]) + "\nGAME 1: DRAW",
      formatTttBoard(["O", "X", "O", "O", "X", "X", "X", "O", "O"]) + "\nGAME 2: DRAW",
      "WINNER: NONE\nA STRANGE GAME.\nTHE ONLY WINNING MOVE IS NOT TO PLAY."
    ];
    if (prefersReducedMotion()) {
      appendConsoleLines(frames.join("\n"));
      return;
    }
    let idx = 0;
    appendConsoleLines(frames[idx++]);
    consoleTimer = setInterval(() => {
      if (!state.terminal || !state.console.open || idx >= frames.length) {
        stopConsoleTimer();
        return;
      }
      appendConsoleLines(frames[idx++]);
      if (idx >= frames.length) stopConsoleTimer();
    }, 260);
  }

  function handleTttMove(pos) {
    const b = state.console.ttt.board;
    if (b[pos] !== " ") {
      appendConsoleLines("SQUARE OCCUPIED. CHOOSE 1-9.");
      return;
    }
    b[pos] = "X";
    if (tttWinner(b) === "X") {
      state.console.ttt.board = null;
      appendConsoleLines(formatTttBoard(b) + "\nYOU WIN.");
      return;
    }
    if (b.every((c) => c !== " ")) {
      state.console.ttt.board = null;
      appendConsoleLines(formatTttBoard(b) + "\nDRAW — NOBODY WINS.");
      return;
    }
    const woprMove = tttBestMove(b, "O");
    if (woprMove >= 0) b[woprMove] = "O";
    if (tttWinner(b) === "O") {
      state.console.ttt.board = null;
      appendConsoleLines(formatTttBoard(b) + "\nWOPR WINS.");
      return;
    }
    if (b.every((c) => c !== " ")) {
      state.console.ttt.board = null;
      appendConsoleLines(formatTttBoard(b) + "\nDRAW — NOBODY WINS.");
      return;
    }
    appendConsoleLines(formatTttBoard(b));
  }

  const CONSOLE_GAMES = [
    "FALKEN'S MAZE",
    "BLACK JACK",
    "GIN RUMMY",
    "HEARTS",
    "BRIDGE",
    "CHECKERS",
    "CHESS",
    "POKER",
    "FIGHTER COMBAT",
    "GUERRILLA ENGAGEMENT",
    "DESERT WARFARE",
    "AIR-TO-GROUND ACTIONS",
    "THEATERWIDE TACTICAL WARFARE",
    "THEATERWIDE BIOTOXIC AND CHEMICAL WARFARE",
    "",
    "GLOBAL THERMONUCLEAR WAR"
  ].join("\n");

  const CONSOLE_HELP = [
    "COMMANDS:",
    "  LIST GAMES                LIST WOPR SIMULATIONS",
    "  JOSHUA                    IDENTIFY SYSTEM",
    "  CHESS                     REQUEST A GAME OF CHESS",
    "  TIC-TAC-TOE [0|1]         PLAY (0 = WOPR VS WOPR, 1 = VS WOPR)",
    "  GLOBAL THERMONUCLEAR WAR  INITIATE SCENARIO",
    "  STATUS                    CURRENT DASHBOARD TELEMETRY",
    "  CLEAR                     CLEAR CONSOLE OUTPUT",
    "  LOGOUT                    TERMINATE SESSION",
    "SHORTCUTS: 1-9 MAXIMISE PANEL · P HOLD/LIVE · / OR ` CONSOLE · ESC CLOSE"
  ].join("\n");

  function buildConsoleStatus() {
    const lines = [cfg.getStatus()];
    if (cipherWrap && !cipherWrap.hidden) {
      const locked = savedCipher.locked.filter((c) => c !== null).length;
      lines.push(`CIPHER: ${CIPHER_TARGET} (${locked}/${CIPHER_LEN} LOCKED)`);
    }
    return lines.join("\n");
  }

  function runConsoleCommand(raw) {
    const text = String(raw || "").trim();
    if (!text) return;
    cmdHistory.push(text);
    historyIdx = cmdHistory.length;
    appendConsoleLines((state.console.loggedIn ? "> " : "LOGON: ") + text);

    const cmd = text.toUpperCase().replace(/\s+/g, " ");

    if (!state.console.loggedIn) {
      if (cmd === "EXIT" || cmd === "QUIT" || cmd === "CLOSE") {
        closeConsole();
        return;
      }
      if (cmd === "JOSHUA") {
        state.console.loggedIn = true;
        syncConsole();
        appendConsoleLines("GREETINGS PROFESSOR FALKEN.\nSHALL WE PLAY A GAME?");
        return;
      }
      if (cmd === "HELP" || cmd === "HELP LOGON" || cmd === "?") {
        appendConsoleLines("HELP NOT AVAILABLE. (HINT: JOSHUA)");
        return;
      }
      appendConsoleLines("IDENTIFICATION NOT RECOGNIZED BY SYSTEM.\nENTER LOGON:");
      return;
    }

    const norm = cmd.replace(/^PLAY\s+/, "").replace(/^TIC\s+TAC\s+TOE\b/, "TIC-TAC-TOE").replace(/^TTT\b/, "TIC-TAC-TOE");

    if (state.console.ttt.board) {
      if (cmd === "QUIT" || cmd === "CANCEL") {
        state.console.ttt.board = null;
        appendConsoleLines("GAME ABORTED.");
        return;
      }
      if (/^[1-9]$/.test(cmd)) {
        handleTttMove(Number(cmd) - 1);
        return;
      }
      if (cmd === "0") {
        appendConsoleLines("VALID MOVES ARE 1-9 (TYPE 'QUIT' TO ABORT, OR 'TIC-TAC-TOE 0' FOR 0 PLAYERS).");
        return;
      }
    }

    if (state.console.ttt.awaitingMode) {
      const modeCmd = cmd.replace(/^['"]|['"]$/g, "").replace(/\s+PLAYERS?$/, "");
      if (modeCmd === "0" || modeCmd === "0P" || modeCmd === "ZERO" || modeCmd === "NONE") {
        startTttZeroPlayers();
        return;
      }
      if (modeCmd === "1" || modeCmd === "1P" || modeCmd === "ONE") {
        startTttOnePlayer();
        return;
      }
      state.console.ttt.awaitingMode = false;
    }

    if (cmd === "CLEAR" || cmd === "CLS") {
      stopConsoleTimer();
      state.console.lines = [];
      if (consoleLogEl) consoleLogEl.textContent = "";
      saveState();
      return;
    }
    if (cmd === "EXIT" || cmd === "QUIT" || cmd === "CLOSE") {
      closeConsole();
      return;
    }
    if (cmd === "LOGOUT" || cmd === "LOGOFF") {
      stopConsoleTimer();
      state.console.loggedIn = false;
      state.console.ttt = { board: null, awaitingMode: false };
      syncConsole();
      appendConsoleLines("--CONNECTION TERMINATED--\nENTER LOGON:");
      return;
    }

    const staticReplies = {
      "HELP": CONSOLE_HELP,
      "?": CONSOLE_HELP,
      "LIST GAMES": CONSOLE_GAMES,
      "GAMES": CONSOLE_GAMES,
      "JOSHUA": "GREETINGS PROFESSOR FALKEN. SHALL WE PLAY A GAME?",
      "HELLO": "GREETINGS PROFESSOR FALKEN. SHALL WE PLAY A GAME?",
      "GREETINGS": "GREETINGS PROFESSOR FALKEN. SHALL WE PLAY A GAME?",
      "CHESS": "EXCELLENT. WHITE TO MOVE. (DASHBOARD TELEMETRY REMAINS ACTIVE.)",
      "HOW ABOUT A NICE GAME OF CHESS?": "EXCELLENT. WHITE TO MOVE. (DASHBOARD TELEMETRY REMAINS ACTIVE.)",
      "GLOBAL THERMONUCLEAR WAR": "WOULDN'T YOU PREFER A GOOD GAME OF CHESS?\nSIMULATING TRAJECTORIES...\nPRIMARY TARGETS: 0 HIT · ESCALATION PROBABILITY: 100%\nWINNER: NONE",
      "GTW": "WOULDN'T YOU PREFER A GOOD GAME OF CHESS?\nSIMULATING TRAJECTORIES...\nPRIMARY TARGETS: 0 HIT · ESCALATION PROBABILITY: 100%\nWINNER: NONE"
    };

    if (Object.prototype.hasOwnProperty.call(staticReplies, cmd)) {
      appendConsoleLines(staticReplies[cmd]);
    } else if (cmd === "STATUS") {
      appendConsoleLines(buildConsoleStatus());
    } else if (norm === "TIC-TAC-TOE") {
      state.console.ttt.board = null;
      state.console.ttt.awaitingMode = true;
      appendConsoleLines("ONE OR TWO PLAYERS? TYPE '1' (VS WOPR) OR '0' (WOPR VS WOPR).");
    } else if (/^TIC-TAC-TOE\s+\[?(1|1P|ONE)(\s+PLAYER)?\]?$/.test(norm)) {
      startTttOnePlayer();
    } else if (/^TIC-TAC-TOE\s+\[?(0|0P|ZERO)(\s+PLAYERS?)?\]?$/.test(norm)) {
      startTttZeroPlayers();
    } else {
      appendConsoleLines("COMMAND NOT RECOGNIZED. TYPE 'HELP' OR 'LIST GAMES'.");
    }
  }

  function syncConsole() {
    if (!consoleEl) return;
    const visible = Boolean(state.terminal) && Boolean(state.console.open);
    consoleEl.hidden = !visible;
    if (consoleTitleEl) {
      consoleTitleEl.textContent = state.console.loggedIn
        ? "WOPR CONSOLE // LOGON: JOSHUA"
        : "WOPR CONSOLE // LOGON REQUIRED";
    }
    if (consolePromptEl) {
      consolePromptEl.textContent = state.console.loggedIn ? ">" : "LOGON:";
    }
    if (consoleInputEl) {
      consoleInputEl.setAttribute("aria-label", state.console.loggedIn ? "WOPR command" : "WOPR logon");
    }
    if (!visible) stopConsoleTimer();
  }

  function openConsole(greeting = null, autoLogon = false) {
    if (!state.terminal || !consoleEl) return;
    state.console.open = true;
    if (autoLogon) state.console.loggedIn = true;
    if (greeting) appendConsoleLines(greeting);
    else if (state.console.lines.length === 0) {
      appendConsoleLines(
        state.console.loggedIn
          ? "GREETINGS PROFESSOR FALKEN. TYPE 'HELP' OR 'LIST GAMES'."
          : "IDENTIFICATION REQUIRED. ENTER LOGON:"
      );
    } else if (consoleLogEl) {
      consoleLogEl.textContent = state.console.lines.join("\n");
    }
    syncConsole();
    saveState();
    if (consoleInputEl && typeof consoleInputEl.focus === "function") consoleInputEl.focus();
  }

  function closeConsole() {
    if (!consoleEl) return;
    state.console.open = false;
    stopConsoleTimer();
    syncConsole();
    saveState();
  }

  function initConsole() {
    consoleEl = h("section", {
      className: "wopr-console",
      role: "dialog",
      "aria-label": "WOPR Command Console"
    });
    consoleEl.hidden = true;

    const bar = h("div", { className: "wopr-console-bar" });
    consoleTitleEl = h("span", {}, "WOPR CONSOLE // LOGON REQUIRED");
    bar.appendChild(consoleTitleEl);
    const closeBtn = h("button", { type: "button" }, "ESC");
    closeBtn.addEventListener("click", closeConsole);
    bar.appendChild(closeBtn);

    consoleLogEl = h("pre", { className: "wopr-console-log" });
    if (state.console.lines.length > 0) {
      consoleLogEl.textContent = state.console.lines.join("\n");
    }

    const row = h("div", { className: "wopr-console-row" });
    consolePromptEl = h("span", {}, "LOGON:");
    row.appendChild(consolePromptEl);
    consoleInputEl = h("input", {
      type: "text",
      className: "wopr-console-input",
      "aria-label": "WOPR command",
      spellcheck: "false",
      autocomplete: "off"
    });
    consoleInputEl.addEventListener("keydown", (ev) => {
      if (!ev) return;
      if (ev.key === "Enter") {
        if (ev.preventDefault) ev.preventDefault();
        const val = consoleInputEl.value;
        consoleInputEl.value = "";
        runConsoleCommand(val);
      } else if (ev.key === "ArrowUp" && cmdHistory.length > 0) {
        if (ev.preventDefault) ev.preventDefault();
        historyIdx = Math.max(0, historyIdx - 1);
        consoleInputEl.value = cmdHistory[historyIdx];
      } else if (ev.key === "ArrowDown" && cmdHistory.length > 0) {
        if (ev.preventDefault) ev.preventDefault();
        historyIdx = Math.min(cmdHistory.length, historyIdx + 1);
        consoleInputEl.value = historyIdx < cmdHistory.length ? cmdHistory[historyIdx] : "";
      }
    });
    row.appendChild(consoleInputEl);

    consoleEl.appendChild(bar);
    consoleEl.appendChild(consoleLogEl);
    consoleEl.appendChild(row);
    document.body.appendChild(consoleEl);
    syncConsole();
    if (!consoleEl.hidden && typeof consoleInputEl.focus === "function") consoleInputEl.focus();
  }

  function initTheme() {
    const themeButton = document.getElementById("theme-toggle");
    const themeMessage = h("div", { className: "theme-message", role: "status" });
    themeMessage.hidden = true;
    document.body.appendChild(themeMessage);
    let messageTimer = null;
    let typeTimer = null;

    showThemeMessage = (text, durationMs, animate = true) => {
      clearTimeout(messageTimer);
      clearInterval(typeTimer);
      typeTimer = null;
      themeMessage.hidden = false;
      if (animate && text.length > 1 && !prefersReducedMotion()) {
        let pos = 1;
        themeMessage.textContent = text.slice(0, pos);
        typeTimer = setInterval(() => {
          ++pos;
          themeMessage.textContent = text.slice(0, pos);
          if (pos >= text.length) {
            clearInterval(typeTimer);
            typeTimer = null;
          }
        }, 35);
      } else {
        themeMessage.textContent = text;
      }
      state.themeMsg = { text, until: Date.now() + durationMs };
      saveState();
      messageTimer = setTimeout(() => {
        clearInterval(typeTimer);
        typeTimer = null;
        themeMessage.hidden = true;
        state.themeMsg = null;
        showPendingCompletion();
        saveState();
      }, durationMs);
    };

    const applyTheme = () => {
      document.body.classList.toggle("terminal", state.terminal);
      if (themeButton) {
        themeButton.setAttribute("aria-pressed", String(state.terminal));
        themeButton.title = state.terminal ? "Switch to standard theme" : "Switch to WOPR Terminal theme";
      }
      syncCipher();
      syncConsole();
    };

    applyTheme();
    if (state.themeMsg) {
      const remaining = state.themeMsg.until - Date.now();
      if (remaining > 0) showThemeMessage(state.themeMsg.text, remaining, false);
      else state.themeMsg = null;
    }
    if (themeButton) {
      themeButton.onclick = () => {
        state.terminal = !state.terminal;
        applyTheme();
        cfg.onThemeChange();
        showThemeMessage(
          state.terminal
            ? "GREETINGS PROFESSOR FALKEN"
            : "THE ONLY WINNING MOVE IS NOT TO PLAY",
          4000
        );
      };
    }
  }

  function handleKeydown(ev) {
    if (ev.key === "Escape" && consoleEl && !consoleEl.hidden) {
      if (ev.preventDefault) ev.preventDefault();
      closeConsole();
      return true;
    }
    if (isEditableTarget(ev.target)) return false;

    if (state.terminal && (ev.key === "/" || ev.key === "`")) {
      if (ev.preventDefault) ev.preventDefault();
      if (consoleEl && !consoleEl.hidden) closeConsole();
      else openConsole();
      return true;
    }
    if (state.terminal && typeof ev.key === "string" && ev.key.length === 1 && /[a-z]/i.test(ev.key)) {
      keyBuffer = (keyBuffer + ev.key.toLowerCase()).slice(-6);
      if (keyBuffer === "joshua") {
        keyBuffer = "";
        openConsole("GREETINGS PROFESSOR FALKEN.\nSHALL WE PLAY A GAME?", true);
        return true;
      }
    } else {
      keyBuffer = "";
    }

    return false;
  }

  function start() {
    initConsole();
    initTheme();
  }

  return { start, initCipher, handleKeydown, snapshot, isActive: () => state.terminal };
}
