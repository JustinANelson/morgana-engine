Package your current branch, diff summary, touched files, and next steps into a structured handoff note for the other LLM (Gemini or Claude):
```powershell
node tools/agent-coord/cli.mjs handoff --to all --next "<what remains to be done>"
```
Run `node tools/agent-coord/cli.mjs status` to confirm the note is recorded.
