# The shared memory (ai-memory, on the NAS)

[akitaonrails/ai-memory](https://github.com/akitaonrails/ai-memory) (MIT, Rust) keeps what the agents learn: one server on the
NAS, the same for Windows and Linux and for every AI that connects (hooks and MCP). It is the reference; Claude Code's own
notes (`~/.claude/projects/*/memory`) are per system and are imported into it. The memory itself is private and never in this repo.

| | |
|---|---|
| Container | `ai-memory`, `akitaonrails/ai-memory:3.8.1` (pinned: an update is a change of tag), as 99:100 on `frutuozoproxy` |
| Port | 49374, LAN only, never through the reverse proxy |
| Data | `/mnt/user/appdata/ai-memory`: `wiki/` (the pages, Markdown in git) is the truth, `db/` the index, rebuilt from it |
| Token | `AI_MEMORY_AUTH_TOKEN` in the Unraid form; clients have it in `~/.config/barch/ai-memory.json` (`url`, `token`) |
| Search | full text and local embeddings (`multilingual-e5-small`, for the Portuguese), then a local reranker (`reranker = "local"` in `/mnt/user/appdata/ai-memory/config.toml`, 250 MB fetched once): better on whole questions (a note that came 8th comes 1st), not on two or three loose words, at about a second a search and 1.6 of the 4 GB the container may use. No LLM provider, nothing leaves the house |

## What it must not know

It records prompts and tool calls by itself, and it does not encrypt what it keeps. So the hooks go in **allowlist** mode: only a
repository with a `.ai-memory.toml` is captured, and that file lists the paths left out. The filter reads commands only
lexically (a script that opens a secret is not seen): secrets still never go through a session. An AI in the cloud
sends whatever it reads from the memory to its own server, like any other text.

## Installing

1. The template and the folder, then **Docker > Add Container > my-ai-memory**, with the token pasted in its field:

       ssh -o ControlMaster=no nas 'install -d -m 700 -o 99 -g 100 /mnt/user/appdata/ai-memory &&
         cat > /boot/config/plugins/dockerMan/templates-user/my-ai-memory.xml' < server/ai-memory/templates/ai-memory.xml

2. `curl http://<nas>:49374/healthz` answers `ok`, and any other address without the token answers 401. The first start downloads
   the embedding model (470 MB) before it answers.
3. Each system: the client (AUR `ai-memory-bin`; on Windows the release's zip, checked against its sha256, in
   `%LOCALAPPDATA%\Programs\ai-memory`; native support is still experimental), then `config.toml` in its data folder
   (`%LOCALAPPDATA%\ai-memory`, `~/.local/share/ai-memory`), readable by the user only:

       server_url = "http://<nas>:49374"
       backfill_on_start = false     # old transcripts were never filtered: they are not sent

       [auth]
       bearer_token = "<token>"

   and the capture mode beside it, which the hooks read: `echo allowlist > ~/.local/share/ai-memory/capture-mode`.

   **Linux:** the hooks are already in this repo's `claude/.claude/settings.json`, without address or token (both come from
   `config.toml`), and do nothing while the client is not installed. Only the MCP server is missing, and no `--apply` is needed:

       claude mcp add --scope user --transport stdio ai-memory -- /usr/bin/ai-memory mcp-bridge

   **Windows**, in this repository:

       ai-memory install-hooks --agent claude-code --capture-mode allowlist --apply
       ai-memory install-mcp --client claude-code --session-aware --apply

4. **Take the token out of Claude's files, after every `--apply`.** The installer writes it in `~/.claude/settings.json`
   (`--auth-token` in each hook) and `~/.claude.json` (`env`), with backups beside them; on Linux the first is this public repo's
   `claude/.claude/settings.json`. Neither needs it, the client reads `config.toml`. Before any sync, `grep` both for
   the token; adding it to `~/.config/barch/private.txt` makes `sync.sh` refuse it too.

What a hook would do with an event, without sending it: `... | ai-memory hook --event post-tool-use --agent claude-code
--server-url <url> --check-capture` (`policy_admits_capture`).

Backup: `docker exec ai-memory ai-memory backup --to /data/backups/<name>.tar.gz`, never a copy of the live database.
