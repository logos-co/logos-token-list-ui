#!/usr/bin/env python3
"""Keep token membership in Token Lists, from wire to visible control, and its hand-off
intent answered from the backend, never from the view."""

import re
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def read(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


rep = read("src/token_list_ui.rep")
backend = read("src/token_list_ui_backend.cpp")
qml = read("src/qml/TokenListView.qml")
metadata = read("metadata.json")

# Basecamp's QML intent path: a view that asks (logos.request) or answers (onIntentRequested,
# logos.respond) itself. Intents go through the backend and intents_module only.
view_files = sorted(p for p in (ROOT / "src").rglob("*") if p.suffix in (".qml", ".js"))
qml_intents = [
    f"{p.relative_to(ROOT)}:{n}: {line.strip()}"
    for p in view_files
    for n, line in enumerate(p.read_text(encoding="utf-8").splitlines(), 1)
    if re.search(r"logos\.(request|respond)\s*\(|onIntentRequested", line)
]

checks = {
    "wire exposes membership write":
        "SLOT(void setTokenEnabled(int chainId, QString address, bool enabled))" in rep,
    "page carries enabled state":
        all(f'QStringLiteral("{key}")' in backend for key in ("enabled", "builtin")),
    "backend delegates ownership to token_list_module":
        "modules().token_list_module.set_token_enabled(chainId, address, enabled)" in backend,
    "refused writes republish the stored state":
        "publishPage();" in backend.split("void TokenListUiBackend::setTokenEnabled", 1)[1]
        and 'QStringLiteral("revision"), ++m_pageRevision' in backend,
    "table has an Enabled column":
        'title: "Enabled"' in qml and "cellDelegate: enabledCell" in qml,
    "switch writes membership":
        "root.backend.setTokenEnabled(root.selectedChainId, rowItem.address, checked)" in qml,
    "pinned built-ins cannot be switched off":
        "!rowItem.builtin" in qml and 'rowItem.builtin ? "Built in"' in qml,
    "wallet handoff intent remains provided":
        '"intent": "evm.token_lists.configure"' in metadata,
    "backend binds intents_module by its contract":
        '"file": "contracts/intents.lidl", "input": "logos-intents-module"' in metadata,
    "backend answers the handoff through intents_module":
        'kConfigureIntent = "evm.token_lists.configure"' in backend
        and "QString TokenListUiBackend::deliver(" in backend
        and '.bind_intents(QStringLiteral("intents_module"))' in backend
        and ".respondAsyncResult(dispatch, ok," in backend
        and "answer(dispatch, true, QString(), kIntentCallMs)" in backend,
    "the view neither asks nor answers an intent":
        bool(view_files) and not qml_intents,
}

failed = [name for name, ok in checks.items() if not ok]
for name, ok in checks.items():
    print(("PASS" if ok else "FAIL") + ": " + name)
for hit in qml_intents:
    print("  " + hit)
if failed:
    raise SystemExit("Token Lists contract failed: " + ", ".join(failed))
