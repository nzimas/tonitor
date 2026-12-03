// A friendly donation reminder before the installer starts. Shown once per browser session; the
// install goes on whether or not the visitor donates.
// Use: <script src="js/donate-nudge.js" defer data-for="#install" data-name="Amalthea"></script>
// The Donate button submits a copy of the page's own PayPal form, in a new tab.
(() => {
  const me = document.currentScript;
  const target = me.dataset.for || "#install";
  const name = me.dataset.name || "this firmware";
  const KEY = "donate-nudge-seen";
  let passing = false;

  const css = document.createElement("link");
  css.rel = "stylesheet";
  css.href = new URL("../css/donate-nudge.css?v=" + (new URL(me.src).searchParams.get("v") || "1"), me.src).href;
  document.head.append(css);

  function seen() { try { return sessionStorage.getItem(KEY) === "1"; } catch { return false; } }
  function remember() { try { sessionStorage.setItem(KEY, "1"); } catch { /* private mode: ask again next time */ } }

  function donate() {
    const page = document.querySelector('form[action*="paypal.com"]');
    if (!page) return;
    const f = document.createElement("form");
    f.action = page.action; f.method = "post"; f.target = "_blank"; f.hidden = true;
    for (const i of page.querySelectorAll('input[type="hidden"]')) {
      const c = document.createElement("input");
      c.type = "hidden"; c.name = i.name; c.value = i.value; f.append(c);
    }
    document.body.append(f); f.submit(); f.remove();
  }

  function ask(button) {
    const d = document.createElement("dialog");
    d.className = "nudge";
    d.setAttribute("aria-labelledby", "nudge-title");
    const plain = me.dataset.plain || (button.className || "btn").replace(/\bprimary\b/, "").trim();
    d.innerHTML = `
      <p class="nudge-mug" aria-hidden="true">🎶</p>
      <h2 id="nudge-title">A tiny tip jar</h2>
      <p>${name} is free and stays free. It's built in spare hours, fueled by a genuine passion for music technology.</p>
      <p>If it makes you happy, a donation of any size helps the next build along.
        If not, no hard feelings: enjoy it all the same.</p>
      <div class="nudge-row">
        <button type="button" class="${plain}" data-act="donate">Donate</button>
        <button type="button" class="${button.className}" data-act="go">Continue</button>
      </div>`;
    const go = () => { d.close(); };
    d.addEventListener("close", () => d.remove());
    d.querySelector('[data-act="donate"]').addEventListener("click", (e) => {
      donate();
      e.currentTarget.textContent = "Thank you!";
      e.currentTarget.disabled = true;
    });
    d.querySelector('[data-act="go"]').addEventListener("click", () => {
      go();
      passing = true;
      try { button.click(); } finally { passing = false; }
    });
    document.body.append(d);
    remember();
    d.showModal();
    d.querySelector('[data-act="go"]').focus();
  }

  document.addEventListener("click", (e) => {
    if (passing || seen()) return;
    const button = e.target.closest && e.target.closest(target);
    if (!button || button.disabled) return;
    e.preventDefault();
    e.stopImmediatePropagation();
    ask(button);
  }, true);
})();
