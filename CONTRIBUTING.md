# Contributing to Enhanced Pinball X

Thank you for helping. These rules keep issues and pull requests quick to read and safe to act on. Issues and pull requests that do not follow the format may be closed until they do.

## The rules

1. **Be respectful.** Talk about the code and the tables, not about people.
2. **EPX problems come here, not to the Visual Pinball team.** If the same table also fails in Visual Pinball X, say so in the issue.
3. **Never attach or link ROMs, or tables you do not have the right to share.** Give the table's name, version and author instead.
4. **One subject per issue, one change per pull request.** No unrelated formatting or line-ending changes.
5. **Only submit what you have the right to submit,** under a licence compatible with [LICENSE](LICENSE). "Source-available" code is not open source.
6. **Only submit what you understand** and can explain.
7. **Say whether you used AI.** See below.

## Issues

Search the existing issues first, then use the form that GitHub offers. A bug report needs:

```
Table        : name, version, author
EPX version  :
System       : Windows / Linux, version
Graphics     : chip and driver version
Picture mode : Exact / Performance
Steps        : what you did, in order
Expected     :
What happened:
Same in VPX  : yes / no / not tested
AI used      : no / yes, for what
```

Attach `last-game.log` (Windows: `%APPDATA%\EPX`, Linux: `~/.local/share/EPX`), and a screenshot if the picture is wrong.

## Pull requests

Open an issue first for anything bigger than a small fix. The description needs:

```
What         : the change, in one or two sentences
Why          : the problem it solves, with a link to the issue
How          : what a reviewer needs to know
Tested on    : tables, system, graphics chip
Performance  : frame times before and after, if the change touches drawing
Picture      : same / different, with screenshots if different
Risks        : what could break
AI used      : no / yes, for what
```

- A change to drawing must be tested on at least two tables, and in both picture modes.
- *Exact* mode must keep the same picture as Visual Pinball X. A faster but different picture belongs in *Performance* mode.
- Fix the engine, not one table.

## AI

EPX itself was written with the help of an AI, so AI is allowed here, under three conditions:

- **You say so,** and what it was for: code, text, analysis. Translation and single-line completion do not count.
- **You have read, understood and tested the result** on real tables. "The AI said it works" is not a test.
- **A fix you could not test or do not fully understand** is opened as a *draft* pull request that says so.

Issues and pull requests that hide the use of AI, or that were sent without being tested, will be closed.

## Code

- The engine follows the style of Visual Pinball X. New drawing code goes in `src/renderer/Epx*.h`.
- Keep changes to the original Visual Pinball files as small as possible: it makes updating from upstream easier.
- The launcher is in `launcher/` (Rust). Every text exists in English and in French.
