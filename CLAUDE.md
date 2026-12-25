# Rime

## Security-sensitive changes

Call out every change that touches any of these areas when you make it, in its
own line of your reply, not inside a feature summary. Say what changed and what
it could expose:

- Networking: requests, URLs fetched, cookies or credentials, TLS or
  certificate handling.
- Messages between pages and the browser: WebUI message handlers, Mojo
  interfaces, IPC, new or changed URL schemes, what web content can reach.
- Files: reading, writing or deleting files, and paths built from input.
- Launching processes or loading DLLs.
- Command-line switches and feature flags, including ones in shortcuts,
  scripts and dev tooling.
- Sandboxing, site isolation, web security and permissions.

Never turn off or weaken the sandbox, site isolation, web security or
certificate checks, and never leave a debugging port or server on by default,
to make a feature work. If a feature seems to need one of these, stop and ask.
Suggest running `/security-review` before such a change is committed.
