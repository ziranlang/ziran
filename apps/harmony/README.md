# Harmony applications

| Application | Scope | Entry |
| --- | --- | --- |
| [Kanban](kanban/README.md) | Harmony's board: the generic [Kryon Kanban](../kryon/README.md) with Harmony agents for starting tasks and chatting with them | `kanban/kanban.tsx` |
| [Cockpit](cockpit/README.md) | Harmony's agent sessions on the phone over the local LAN: status, activity, latest output and filters | `cockpit/cockpit.tsx` |

Harmony's other application repositories include [Code](code/README.md),
[Xcode](xcode/README.md), [Gitea Cockpit](gitea-cockpit/README.md) and
[Gitea Ops](gitea-ops/README.md).

Harmony applications build Harmony-specific features on top of generic Ziran
applications and modules. Each is its own repository in the
[`harmony`](https://git.waozi.xyz/harmony) organization on Gitea, pinned in this
directory as a Git submodule. The generic applications they build on stay free
of Harmony code.

Run `ziran install` in the app directory before checking or building it.
