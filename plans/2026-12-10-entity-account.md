# Entity account management

Proposal for review, 2026-12-10. Production changes require the account contract decisions in the proposal.

- [Full proposal and screen index](2026-12-10-entity-account/index.html)
- [Code-native mockups](2026-12-10-entity-account/mockup.html)
- [Offline review build and captures](2026-12-10-entity-account/README.md)

Keep the existing ML-DSA-44 identity and its encrypted records. Add a distinct
server-password credential through one account flow. Import supported key
files through one action and preserve existing server copies. Activation and
encrypted data access require the existing identity key.
Make a private-key file export available from an unlocked Entity session and
keep the optional device PIN local. Review the staged implementation and
acceptance criteria in the full proposal before editing the application or node.
