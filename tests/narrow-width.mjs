// At a phone's width nothing on any screen of the app passes the view's right edge: not
// configured, each tab with a list URL and a custom token in it, the notices, and the import
// dialog, which is a sheet there; the tokens are cards. Widened again, the tokens are a table.
// Every test file shares one window size, so this narrows the view itself. Run with
// `nix run .#ui-tests`.
import { resolve } from "node:path";

const root = process.env.LOGOS_QT_MCP || new URL("../result-mcp", import.meta.url).pathname;
const { test, run } = await import(resolve(root, "test-framework/framework.mjs"));

// A phone's width, less nothing: the view is the app's whole area.
const PHONE = 360;
const WIDE = 1100;
// The custom token the tests add.
const CUSTOM = "0x2222222222222222222222222222222222222222";

// Evaluated in the context of the object, so the view's ids resolve.
async function evalOn(app, objectName, expression) {
  const match = ((await app.findByProperty("objectName", objectName)).matches ?? [])[0];
  if (!match) throw new Error(`no ${objectName}`);
  const res = await app.inspector.send("evaluate", { objectId: match.id, expression });
  if (res.error) throw new Error(`${expression}: ${res.error}`);
  return res.result;
}
const onRoot = (app, expression) => evalOn(app, "tokenListRoot", expression);

// The outermost visible items under `from` (the view, or a dialog's own item, which sits in the
// window's overlay) whose left or right edge passes the view's. What a clipping item that scrolls
// sideways holds, such as a tab bar, is cut at its edges; a scroll view that scrolls down, or a
// table showing cards, holds nothing past them.
const pastTheEdge = (from) => `(function () {
  var out = [];
  function walk(it, inside) {
    if (!it || !it.visible || it.width <= 0) return;
    var x = it.mapToItem(root, 0, 0).x, right = x + it.width;
    var past = right > root.width + 1 || x < -1;
    if (past && inside) {
      out.push((it.objectName ? it.objectName + " " : "")
               + String(it).replace(/\\(0x.*$/, "") + " " + Math.round(x) + ".." + Math.round(right));
      return;
    }
    if (it.clip && it.contentWidth > it.width + 1) return;
    for (var i = 0; i < it.children.length; i++)
      walk(it.children[i], !past);
  }
  walk(${from}, true);
  return JSON.stringify(out);
})()`;

// Laid out again after a change, then nothing past the edge.
async function nothingPastTheEdge(app, what, from = "root") {
  let past = [];
  await app.waitFor(async () => {
    past = JSON.parse(await onRoot(app, pastTheEdge(from)));
    if (past.length) throw new Error(past.join(", "));
  }, { timeout: 5000, interval: 250, description: `${what} inside the view` });
}

async function until(app, expression, description, timeout = 30000) {
  await app.waitFor(async () => {
    if ((await onRoot(app, expression)) !== true) throw new Error(`not yet: ${expression}`);
  }, { timeout, interval: 250, description });
}

test("narrow width: the backend answers", async (app) => {
  await until(app, "ready && configState !== 'unready'", "token_list to answer", 60000);
});

// Without the tabs to fill the page, what is on it stays at the top rather than spread down it.
async function keptTogether(app) {
  const bottom = await evalOn(app, "deviceWideNote", "mapToItem(null, 0, 0).y + height");
  const top = await evalOn(app, "initDefaultsCard", "mapToItem(null, 0, 0).y");
  const most = await onRoot(app, "Theme.spacing.small + 1");
  if (top - bottom > most) throw new Error(`the card is ${Math.round(top - bottom)} px under the note`);
}

// Each test file starts on a profile of its own, so nothing is configured yet.
async function notConfigured(app) {
  const state = await onRoot(app, "configState");
  if (state !== "unconfigured") throw new Error(`token_list is ${state}, not unconfigured`);
}

test("narrow width: not configured, the page's parts stay at the top", async (app) => {
  await notConfigured(app);
  await keptTogether(app);
});

test("narrow width: at a phone's width, not configured fits", async (app) => {
  await onRoot(app, `root.anchors.fill = undefined; root.width = ${PHONE}; root.width`);
  await notConfigured(app);
  await nothingPastTheEdge(app, "the not-configured screen");
  await keptTogether(app);
});

test("narrow width: the built-in defaults are used", async (app) => {
  await onRoot(app, "configState === 'unconfigured' ? backend.initDefaults() : null");
  await until(app, "configState === 'configured' && chains.length > 0", "the built-in defaults");
});

test("narrow width: a list URL and a custom token are added", async (app) => {
  await onRoot(app, `backend.addListUrl("https://tokens.example.org/a-rather-long-list-name/v2/tokenlist.json")`);
  await until(app, "listUrls.length > 0", "the list URL stored");
  await onRoot(app, `backend.addCustomToken(JSON.stringify({ chainId: 1,
    address: "${CUSTOM}", name: "Narrow Width Test Token",
    symbol: "NWT", decimals: 6 }))`);
  await until(app, "counts.custom !== undefined && counts.custom > 0", "the custom token stored");
});

// A token's card: whether its switch can be used, and whether it has a ⋯.
async function card(app, address) {
  return {
    switchable: await evalOn(app, "tokenEnabled_" + address, "enabled"),
    menu: await evalOn(app, "tokenCard_" + address, "menu !== null"),
  };
}

test("narrow width: the tokens are cards, and fit", async (app) => {
  await onRoot(app, "tabs.currentIndex = 0");
  await nothingPastTheEdge(app, "the tokens");
  if ((await evalOn(app, "tokenTable", "showingCards")) !== true) throw new Error("the tokens are a table");
  // A built-in token's card: its switch stays on, and there is nothing to remove.
  const builtin = await onRoot(app, `(function () {
    for (var i = 0; i < pageRows.count; ++i) if (pageRows.get(i).builtin) return pageRows.get(i).address
    return "" })()`);
  if (!builtin) throw new Error("no built-in token on the first page");
  const b = await card(app, builtin);
  if (b.switchable !== false || b.menu !== false)
    throw new Error(`a built-in token's card: switchable ${b.switchable}, ⋯ ${b.menu}`);
  // The custom token's card: its switch works, and its ⋯ has Remove.
  await onRoot(app, `searchBar.text = "Narrow Width"`);
  await until(app, "pageTotal === 1", "the custom token alone");
  await nothingPastTheEdge(app, "the custom token's card");
  const c = await card(app, CUSTOM);
  if (c.switchable !== true || c.menu !== true)
    throw new Error(`the custom token's card: switchable ${c.switchable}, ⋯ ${c.menu}`);
  await onRoot(app, `searchBar.text = ""`);
});

test("narrow width: lists and network fit, with the proxy notice", async (app) => {
  await onRoot(app, "tabs.currentIndex = 1");
  await nothingPastTheEdge(app, "lists and network");
  await onRoot(app, "proxyRequiredSwitch.checked = true");
  if ((await evalOn(app, "proxyRequiredNotice", "visible")) !== true) throw new Error("no proxy notice");
  await nothingPastTheEdge(app, "lists and network with the proxy notice");
  await onRoot(app, "proxyRequiredSwitch.checked = false");
});

test("narrow width: custom tokens fit, with an error under its field", async (app) => {
  await onRoot(app, "tabs.currentIndex = 2");
  await nothingPastTheEdge(app, "custom tokens");
  await onRoot(app, `customChainField.text = "1"; customAddressField.text = "0x12"`);
  await evalOn(app, "addCustomTokenButton", "clicked()");
  if ((await evalOn(app, "customAddressFormField", "errorItem.visible")) !== true)
    throw new Error("no error under the contract address");
  await nothingPastTheEdge(app, "custom tokens with an error");
  await onRoot(app, `addressError = ""; customAddressField.text = ""`);
});

test("narrow width: the import dialog fits", async (app) => {
  await onRoot(app, "importDialog.open(); importReplace.checked = true");
  await until(app, "importDialog.opened", "the import dialog");
  if ((await evalOn(app, "importReplaceNotice", "visible")) !== true) throw new Error("no replace notice");
  await nothingPastTheEdge(app, "the import dialog", "importDialog.contentItem.parent");
  await onRoot(app, "importReplace.checked = false; importDialog.close()");
  await until(app, "!importDialog.visible", "the import dialog closed");
});

test("narrow width: widened again, the tokens are a table, and fit", async (app) => {
  await onRoot(app, `tabs.currentIndex = 0; root.width = ${WIDE}`);
  if ((await evalOn(app, "tokenTable", "showingCards")) !== false) throw new Error("the tokens are cards");
  await nothingPastTheEdge(app, "the tokens");
  await onRoot(app, "root.anchors.fill = root.parent");
});

run();
