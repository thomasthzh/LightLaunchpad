/* LightLaunchpad Live Spotlight Simulator (Zero-dependency, pure browser simulation) */
(() => {
  const input = document.getElementById("llp-spotlight-input");
  const list = document.getElementById("llp-spotlight-list");
  const pill = document.getElementById("llp-dynamic-pill");
  const chips = [...document.querySelectorAll("[data-llp-cmd]")];
  if (!input || !list || !pill) return;

  const APPS = [
    { dot: "飞", bg: "#38BDF8", name: "飞书 Feishu", sub: "应用 · 回车即刻启动" },
    { dot: "VS", bg: "#3B82F6", name: "Visual Studio Code", sub: "应用 · 开发工具" },
    { dot: "Ev", bg: "#10B981", name: "季度设计评审.pdf", sub: "Everything 本地文件 · < 3ms" },
    { dot: "SA", bg: "#6366F1", name: "SyncAction", sub: "应用 · 跨浏览器协作" },
    { dot: "TU", bg: "#F97316", name: "T解压 · TUnpack", sub: "应用 · 原生解压工作台" },
  ];

  const COMMANDS = [
    { dot: "?", bg: "#64748B", name: "? — 全部前缀发现", sub: "pw / f / > / = 即时计算" },
    { dot: "PW", bg: "#8B5CF6", name: "pw <关键词>", sub: "AES-256-GCM 本地加密密码库自动填充" },
    { dot: "F", bg: "#10B981", name: "f <文件名>", sub: "直连 Everything 1.4/1.5 IPC 秒搜全盘" },
    { dot: ">", bg: "#F59E0B", name: ">recycle / >sleep", sub: "系统热词指令 · 零冲突直达" },
    { dot: "=", bg: "#0EA5E9", name: "128*36", sub: "内联数学计算器 · 回车复制结果" },
  ];

  function safeEvalArithmetic(expr) {
    const clean = String(expr || "").replace(/\s+/g, "");
    if (!/^[0-9+\-*/().]+$/.test(clean) || !/[0-9]/.test(clean)) return null;
    const tokens = clean.match(/\d+(?:\.\d+)?|[+\-*/()]/g);
    if (!tokens) return null;
    const ops = [];
    const vals = [];
    const prec = { "+": 1, "-": 1, "*": 2, "/": 2 };
    function applyOp() {
      const op = ops.pop();
      const b = vals.pop();
      const a = vals.pop();
      if (a === undefined || b === undefined) throw new Error("invalid");
      if (op === "+") vals.push(a + b);
      else if (op === "-") vals.push(a - b);
      else if (op === "*") vals.push(a * b);
      else if (op === "/") vals.push(b === 0 ? NaN : a / b);
    }
    try {
      for (const tk of tokens) {
        if (/^\d/.test(tk)) vals.push(Number(tk));
        else if (tk === "(") ops.push(tk);
        else if (tk === ")") {
          while (ops.length && ops[ops.length - 1] !== "(") applyOp();
          if (!ops.length) return null;
          ops.pop();
        } else {
          while (ops.length && ops[ops.length - 1] !== "(" && prec[ops[ops.length - 1]] >= prec[tk]) applyOp();
          ops.push(tk);
        }
      }
      while (ops.length) {
        if (ops[ops.length - 1] === "(") return null;
        applyOp();
      }
      return vals.length === 1 && Number.isFinite(vals[0]) ? vals[0] : null;
    } catch { return null; }
  }

  function renderRows(rows, pillText) {
    pill.innerHTML = `<span class="llp-pill-dot" aria-hidden="true"></span><span></span>`;
    pill.lastElementChild.textContent = pillText;
    list.innerHTML = "";
    rows.slice(0, 4).forEach((r, idx) => {
      const row = document.createElement("div");
      row.className = "gp-row" + (idx === 0 ? " is-focus" : "");
      const dot = document.createElement("span");
      dot.className = "gp-app-dot";
      dot.style.background = r.bg;
      dot.textContent = r.dot;
      const body = document.createElement("div");
      const name = document.createElement("div");
      name.className = "gp-name";
      name.textContent = r.name;
      const sub = document.createElement("div");
      sub.className = "gp-sub";
      sub.textContent = r.sub;
      body.appendChild(name);
      body.appendChild(sub);
      row.appendChild(dot);
      row.appendChild(body);
      list.appendChild(row);
    });
  }

  function update(raw) {
    const q = String(raw || "").trim();
    if (!q) {
      renderRows(APPS.slice(0, 3), "DynamicPill · 待命（试着输入 ?、pw 、f 、>recycle 或 128*36）");
      return;
    }
    if (q === "?") {
      renderRows(COMMANDS, "DynamicPill · 已列出 5 组内置指令前缀");
      return;
    }
    if (q.toLowerCase().startsWith("pw")) {
      const kw = q.slice(2).trim() || "github";
      renderRows([
        { dot: "PW", bg: "#8B5CF6", name: `解锁 · ${kw}（演示账号）`, sub: "AES-256-GCM 本地密文 · 仅模拟演示，不触碰真实凭据" },
        { dot: "QQ", bg: "#38BDF8", name: "QQ / 邮箱快速填充", sub: "跨浏览器与桌面窗体自动输入" },
        { dot: "+", bg: "#64748B", name: "pw + 新建加密条目", sub: "DPAPI 保护主密钥，零云端同步" },
      ], `DynamicPill · Vault 本地密码库模式（模拟匹配 “${kw}”）`);
      return;
    }
    if (q.toLowerCase().startsWith("f ") || q.startsWith("/")) {
      const kw = q.replace(/^(f\s+|\/)/i, "").trim() || "report";
      renderRows([
        { dot: "Ev", bg: "#10B981", name: `${kw}_final.pdf`, sub: "D:\\Docs · Everything IPC · 2.1 ms" },
        { dot: "Ev", bg: "#059669", name: `${kw}-notes.md`, sub: "H:\\THZH-Profile-Hub · 2.4 ms" },
      ], `DynamicPill · Everything 纯文件直搜 “${kw}”`);
      return;
    }
    if (q.startsWith(">")) {
      renderRows([
        { dot: ">", bg: "#F59E0B", name: `执行系统指令：${q}`, sub: "演示模式 · 真实端支持 >recycle / >sleep / >lock" },
      ], `DynamicPill · 热词指令就绪：${q}`);
      return;
    }
    const calc = safeEvalArithmetic(q);
    if (calc !== null) {
      renderRows([
        { dot: "=", bg: "#0EA5E9", name: `${q} = ${calc}`, sub: "回车直接复制结果到剪贴板" },
      ], `DynamicPill · 即时计算结果：${calc}`);
      return;
    }
    const low = q.toLowerCase();
    const hits = APPS.filter((a) => (a.name + " " + a.sub).toLowerCase().includes(low));
    renderRows(hits.length ? hits : [{ dot: "?", bg: "#64748B", name: `未命中 “${q}”`, sub: "尝试输入 ? 查看指令，或 f 关键词搜全盘文件" }],
      `DynamicPill · 混合检索命中 ${hits.length} 项`);
  }

  input.addEventListener("input", () => update(input.value));
  chips.forEach((c) => {
    c.addEventListener("click", () => {
      input.value = c.dataset.llpCmd || "";
      update(input.value);
      input.focus();
    });
  });
  update("");
})();
