# HFind

A keyboard-driven Qt 6 launcher for Omarchy Linux. Search for files, calculate, look up words offline, search Google, and ask Codex about files or screenshots.

![HFind search bar](preview.png)

## Install on Omarchy

From a terminal in this project folder, install the build dependencies, run the tests, then install for your user.

```bash
sudo pacman -S --needed base-devel cmake qt6-base qt6-declarative qt6-svg fd glib2 wayland wayland-protocols wl-clipboard
bin/test
cmake --install build --prefix "$HOME/.local"
systemctl --user daemon-reload
systemctl --user enable --now glassfind-focus.service
"$HOME/.local/bin/glassfind"
```

If you’re upgrading, run `systemctl --user restart glassfind-focus.service` after installation so the selection helper uses the updated socket path.

The executable and desktop ID are `glassfind` for compatibility. Keep the installed data folder alongside the executable under the same prefix. Both dictionaries ship in this repository.

- File search uses `fd`. Files open through `gio` and folders through Folio.
- AI chat requires the Codex CLI on your PATH, signed in to your own account. The tests simulate Codex.
- Screen capture requires a compatible Wayland compositor, `grim`, and `slurp`.

## Optional Alt+Space shortcut

On Omarchy with Lua configuration, make sure `~/.local/bin` is on your session PATH. Add this rule to `~/.config/hypr/hyprland.lua` after Omarchy loads.

```lua
o.window("^glassfind$", { float = true, center = true })
```

To replace the current Alt+Space binding, add the following to `~/.config/hypr/bindings.lua` and reload Hyprland.

```lua
o.rebind("ALT + SPACE", "HFind", function()
  for _, window in ipairs(hl.get_windows()) do
    if window.class == "glassfind" then
      hl.dispatch(hl.dsp.window.close({ window = window }))
      return
    end
  end
  hl.exec_cmd(o.launch("glassfind"))
end)
```

## Usage

On Hyprland, select text and open HFind before switching windows. The glassfind-focus user service tracks changes to focus and primary selection without reading text. HFind uses wl-paste at launch and copies the result to the regular clipboard. Explicit launch queries take priority. If the helper is unavailable, HFind opens empty.

Type arithmetic like `6*7` directly to see the hcalc result. Press Enter to copy it or click Google to search for the expression.

Type a query and press Enter to search Google in your browser.
Drag the search bar to move the window, even with a query entered. Click to position the cursor and use Shift+Arrow to select text.


Type `hfile`, `hdict` or `hcalc` and press Space to enter the section. Type just the filename, word or expression. Use the back arrow or press Backspace in an empty input to return to search.

Use `hdict curious` or `hdict ice cream` to look up English words and phrases offline. Use ↑ and ↓ to select a meaning, then press Enter or click to copy the definition. Entries can include IPA pronunciations, usage labels, examples, synonyms and antonyms. Click **Word origin** to expand an etymology when one is available.

Use `hfile report` to search for files. HFind searches your home directory using fd. It includes hidden files and honors Omarchy Find exclusions. It shows up to 500 matches, shortest paths first.

Click a result or press Enter to open a file in its default app or a folder in Folio. Press Ctrl+Enter to open the parent folder.

Type `hai` and a question to chat inline using a signed-in Codex CLI (the last six exchanges are included with each follow-up), or `hcalc` and an expression for live arithmetic. Use a decimal point, parentheses, +, -, *, /, ^ and postfix %.

Ask for an attachment with `hai create a PNG of a mountain lake` or `hai make a CSV of the planets`. Codex runs in a temporary workspace for each request. Image generation depends on your Codex account, and document formats depend on available tools. Click an image thumbnail or **Preview** to enlarge it, then press Esc to return to chat. Click **Open** on any generated file to save it and launch it in the default app. Opening it again reuses the saved copy. Click **Download** under a reply to save a file to `Downloads/HFind/`. Duplicate names get a number. Save generated files before changing conversations or closing HFind.

To ask about your screen, type `hai ` and click the monitor beside **+**. Choose **Select region** and drag a rectangle (Esc cancels), or choose **Entire screen** for all displays. HFind hides while capturing. Click the attached screenshot to review it or **×** to remove it. Enter sends the question and attachments to Codex. Each capture is a single snapshot. Capture again for a changed screen. Screenshots use `grim` and `slurp` on Wayland and are excluded from chat history.

Type `hai ` to open chat. Use **+** or drop files onto the chat to attach them to the next request. Codex can read those files when you send. Press Enter to send, Shift+Enter for a new line, or the square button to stop. The sidebar searches completed chats by message text. Select a chat to continue it or use its trash button to delete it.

Chat text is saved locally in plain JSON under the app data directory (`~/.local/share/glassfind/chats` by default). This includes any file content quoted in a reply. Attachments are temporary. Reattach a file to use it in another request.

Use **History** or Ctrl+H in Files, Calculator, Dictionary, or AI. Files, Calculator, and Dictionary each keep the last 100 distinct successful queries locally in `~/.local/share/glassfind/chats/recents/`, with a path, result, or definition. A query is saved after a short pause or when you use a result. Search the drawer, then click an entry or press Enter to restore it. Use × to remove one entry or **Clear history** to clear the current section. Removing file history leaves your files untouched. HFind does not record Google searches.

| Key | Action |
|---|---|
| Alt+Space | Open or close HFind |
| ↑ / ↓ | Select |
| Enter | Open, send query or copy result |
| Ctrl+Enter | Open the parent folder in Files |
| Ctrl+H | Toggle history for the current section |
| Ctrl+L | Select input |
| F1 / Ctrl+? | Help |
| Esc | Dismiss |
| Ctrl+W / Ctrl+Q | Close |

## License

The application code uses the [MIT license](LICENSE). The bundled dictionaries have separate terms below.

### Dictionary data

The primary dictionary uses [English Wiktionary via Kaikki](https://kaikki.org/dictionary/English/). Its adapted data is distributed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). See [attribution and changes](share/wiktionary/NOTICE). To refresh it, download the [compressed JSONL](https://kaikki.org/dictionary/English/kaikki.org-dictionary-English.jsonl.gz), run `bin/build-wiktionary path/to/english.jsonl.gz` and reinstall. The app reads the index from `share/glassfind/wiktionary` under the install prefix. No lookup leaves the device.

The fallback dictionary comes from [WordNet 3.0](share/wordnet/LICENSE), copyright 2006 by Princeton University. The packaged data is included in the executable. To rebuild the index, download the [NLTK WordNet archive](https://raw.githubusercontent.com/nltk/nltk_data/gh-pages/packages/corpora/wordnet.zip) and run `python3 bin/build-dictionary path/to/wordnet.zip` before building.
