"""Exercise the standalone file offline, without a server or a keyboard device."""

from itertools import product
from pathlib import Path

from playwright.sync_api import expect, sync_playwright


PAGE = Path(__file__).resolve().parents[1] / "docs/layout-check.html"
# Use the symbols in the README as the oracle, independent of the page's state.
LAYOUTS = {('"', "@"): "JIS", ("@", "["): "US"}
CHOICES = {
    "layout": {"jis": "JIS", "us": "US"},
    "shift2": {"quote": '"', "at": "@", "other": "その他"},
    "right-of-p": {"at": "@", "bracket": "[", "other": "その他"},
}


def choose(board, field, value):
    label = board.locator(f'label:has(input[name$="-{field}"][value="{value}"])')
    expect(label).to_contain_text(CHOICES[field][value])
    label.click()


def reset(board):
    board.locator('button[type="reset"]').click()
    expect(board.locator("input:checked")).to_have_count(0)
    expect(board.get_by_role("status")).to_contain_text("選択待ち")
    expect(board.get_by_role("status")).not_to_contain_text("相当")


def check_combinations(board):
    result = board.get_by_role("status")
    expect(result).to_be_visible()
    for values in product(*[(None, *options) for options in CHOICES.values()]):
        if board.locator("input:checked").count():
            reset(board)
        for field, value in zip(CHOICES, values):
            if value:
                choose(board, field, value)
        message = f"{board} — {values}"
        if None in values:
            expect(result, message).to_contain_text("選択待ち")
            continue
        wanted, first, second = (CHOICES[k][v] for k, v in zip(CHOICES, values))
        actual = LAYOUTS.get((first, second))
        if not actual:
            expect(result, message).to_contain_text("判定保留")
            expect(result, message).not_to_contain_text("相当")
            expect(result, message).to_contain_text("英数（A）")
        else:
            expect(result, message).to_contain_text(actual + " 相当")
            if actual == wanted:
                expect(result, message).to_contain_text("希望配列と一致")
                expect(result, message).to_contain_text("変更不要")
            else:
                expect(result, message).to_contain_text("希望配列と不一致")
                x, y = next(pair for pair, layout in LAYOUTS.items() if layout == wanted)
                expect(result, message).to_contain_text(
                    f"希望の {wanted} は「{x}」「{y}」、入力は「{first}」「{second}」"
                )
                expect(result, message).to_contain_text("再確認")
                expect(result, message).to_contain_text("個別指定")
    reset(board)


def check_pair(a, b):
    for board, layout in ((a, "jis"), (b, "us")):
        choose(board, "layout", layout)
        choose(board, "shift2", "quote")
        choose(board, "right-of-p", "at")
    expect(a.get_by_role("status")).to_contain_text("希望配列と一致")
    expect(b.get_by_role("status")).to_contain_text("希望配列と不一致")
    choose(b, "layout", "jis")
    for board in (a, b):
        expect(board.get_by_role("status")).to_contain_text("希望配列と一致")
    choose(b, "layout", "us")
    choose(b, "shift2", "at")
    expect(b.get_by_role("status")).to_contain_text("判定保留")
    choose(b, "right-of-p", "bracket")
    expect(b.get_by_role("status")).to_contain_text("希望配列と一致")
    reset(a)
    expect(b.locator("input:checked")).to_have_count(3)
    expect(b.get_by_role("status")).to_contain_text("US 相当")


def check_keyboard(page, a):
    for key in ("Tab", "Space", "Tab", "Space", "Tab", "Space"):
        page.keyboard.press(key)
    expect(a.get_by_role("status")).to_contain_text("希望配列と一致")
    page.keyboard.press("ArrowRight")
    expect(a.get_by_role("status")).to_contain_text("判定保留")
    page.keyboard.press("Tab")
    page.keyboard.press("Space")
    expect(a.locator("input:checked")).to_have_count(0)
    expect(a.get_by_role("status")).to_contain_text("選択待ち")


def main():
    errors = []
    with sync_playwright() as p:
        browser = p.chromium.launch()
        with browser.new_context(offline=True) as context:
            page = context.new_page()
            page.on("pageerror", lambda error: errors.append(str(error)))
            context.on("request", lambda r: errors.append(r.url))
            page.on("console", lambda m: errors.append(m.text) if m.type == "error" else None)
            page.set_content(PAGE.read_text(encoding="utf-8"))
            a, b = (page.get_by_role("form", name="キーボード " + key) for key in "AB")
            expect(page.locator("input:checked")).to_have_count(0)
            check_keyboard(page, a)
            for board in (a, b):
                check_combinations(board)
            check_pair(a, b)
            page.set_viewport_size({"width": 320, "height": 640})
            if page.evaluate("document.documentElement.scrollWidth > innerWidth"):
                raise AssertionError("Page overflows at 320px")
        with browser.new_context(offline=True, java_script_enabled=False) as context:
            page = context.new_page()
            page.set_content(PAGE.read_text(encoding="utf-8"))
            expect(page.get_by_role("form")).to_have_count(0)
            for (first, second), layout in LAYOUTS.items():
                expect(page.locator("main")).to_contain_text(f"{layout} は「{first}」「{second}」")
        browser.close()
    if errors:
        raise AssertionError(errors)
    print("PASS: 48 states per keyboard, keys, edits, reset, 320px, offline, JS disabled")


if __name__ == "__main__":
    main()
