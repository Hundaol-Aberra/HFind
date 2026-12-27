# HFind

A keyboard-driven Qt 6 launcher for Omarchy Linux. Search for files, calculate, look up words offline, search Google, and ask Codex about files or screenshots.

![HFind search bar](preview.png)

## Install on Omarchy

These instructions assume an Omarchy desktop with Hyprland’s Lua configuration. Run the commands in a terminal as your normal user. Only the package installation needs `sudo`. If you already have HFind, skip to [Update HFind](#update-hfind).

### 1. Install dependencies

```bash
sudo pacman -S --needed git base-devel cmake qt6-base qt6-declarative qt6-svg \
  wayland wayland-protocols wl-clipboard fd glib2
```

### 2. Download HFind

```bash
mkdir -p ~/Projects
cd ~/Projects
git clone https://github.com/Hundaol-Aberra/HFind.git
cd HFind
```

Both offline dictionaries are included.

### 3. Build, test and install

```bash
bin/test && cmake --install build --prefix "$HOME/.local"
```

`bin/test` builds HFind and runs the tests. The install runs only if the tests pass. Look for `100% tests passed` followed by the installed files. Keep the executable and dictionaries under the same prefix.

### 4. Start the selection helper

```bash
systemctl --user daemon-reload
systemctl --user enable --now glassfind-focus.service
systemctl --user is-active glassfind-focus.service
```

Expect `active`. This helper lets HFind use text selected in the current window. Without it, you can still type queries. HFind keeps the name `glassfind` for its executable, service prefix and desktop ID.

### 5. Try the launcher

```bash
"$HOME/.local/bin/glassfind" '6*7'
```

You should see **42**. Press **Esc** to close. Run `command -v glassfind` and check that it points to `~/.local/bin/glassfind`. If the command is missing, add `~/.local/bin` to your desktop session’s PATH and sign out and back in before setting up the shortcut.

### 6. Configure the opening and closing animation

Add these rules to `~/.config/hypr/hyprland.lua` after Omarchy loads. Replace any older HFind window rules. The first rule lets HFind handle the animation. The second keeps the desktop blur from covering the transparent edges during the center-out reveal and reverse close.

```lua
o.window("^glassfind$", { float = true, center = true, no_anim = true, border_size = 0, no_shadow = true })
o.window({ class = "^glassfind$", title = "^HFind — Transition.*" }, { no_blur = true })
```

### 7. Bind Alt+Space

This replaces the existing **Alt+Space** action. Add this block to `~/.config/hypr/bindings.lua`, replacing any older HFind binding. It toggles HFind on the current workspace or the visible scratchpad.

```lua
o.rebind("ALT + SPACE", "HFind", function()
  local special = hl.get_active_special_workspace()
  local scratchpad = special and special.name == "special:scratchpad"
  local active = scratchpad and special or hl.get_active_workspace()
  for _, window in ipairs(hl.get_windows()) do
    if window.class == "glassfind" and active and window.workspace and window.workspace.id == active.id then
      hl.dispatch(hl.dsp.window.close({ window = window }))
      return
    end
  end
  if scratchpad then
    -- Launch directly so Hyprland can apply the scratchpad rule to this process.
    hl.exec_cmd("glassfind", { workspace = "special:scratchpad silent" })
  else
    hl.exec_cmd(o.launch("glassfind"))
  end
end)
```

Reload Hyprland and check for configuration errors.

```bash
hyprctl reload
hyprctl configerrors
```

If no errors appear, press **Alt+Space** to open HFind and press it again to close. If the shortcut fails, repeat step 5 to check the executable and PATH.

### Optional features

- **AI chat** uses the Codex CLI. Install it separately, sign in with your own account and check that `codex` is on your PATH. The test suite simulates Codex.
- **Screenshots in chat** require Wayland and `sudo pacman -S --needed grim slurp`.
- **File search** uses `fd`. HFind opens files with `gio` and folders with Folio.

## Update HFind

Close HFind and open a terminal in your existing checkout. Adjust the first line if you cloned elsewhere. Run each step only after the previous one succeeds.

```bash
cd ~/Projects/HFind
git pull --ff-only
bin/test && cmake --install build --prefix "$HOME/.local"
systemctl --user daemon-reload
systemctl --user enable glassfind-focus.service
systemctl --user restart glassfind-focus.service
```

If you’re updating from a version without the elastic reveal, replace the old window rules and shortcut using steps 6 and 7 above. Git updates the repository only. Your Hyprland configuration stays separate.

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
