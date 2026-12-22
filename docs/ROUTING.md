# Network routing

Use **Rules → Redirects** or press **Options** on Rules. Start with one exact hostname and an endpoint you control. No redirects are created during an upgrade.

![Network routing with example entries](routing.png)

## Test one rule

1. Choose **New redirect**. Enter a hostname without a scheme, port, path or wildcard. Enter one or both IP addresses. The on-screen keyboard accepts the colon in IPv6 addresses. Press Options to submit each field.
2. Leave **While game is active** empty for all apps, or press Cross to choose a tile. Square in the picker switches to manual title ID entry. Left and Right cycle saved profile IDs. Square clears the ID. A title rule can be saved independently of a profile.
3. Use Cross to toggle a switch, Left to turn it off or Right to turn it on. Keep **Include subdomains** off unless you manage the whole domain. Add an optional name. **Enabled** controls persistent use. A temporary test always enables its draft. Circle discards edits from the editor. On the review screen, Circle returns to the editor.
4. Press **Triangle** to review the five-minute test, then Cross to confirm. Switch to the game and trigger a new lookup. Closing Media leaves the timer running in the ELF. Only one test can run at a time.
5. Open **Activity** to check for a Redirect entry. For more detail, start a capture in **Activity → Options** before reproducing the lookup. A DNS response cannot prove that a connection succeeded.
6. In **Network routing → Temporary test**, press Cross to stop or Triangle to edit and keep the running test. Press Options and review the scope and both destination addresses before confirming a save. Saving or deleting a redirect ends the temporary test. Expiry and service restarts discard the test and leave saved rules intact.

![Editing an example game rule](redirect.png)

**Quick rollback.** On the routing screen, press Options and confirm **Pause all redirects**. This stops the test and suspends the saved redirects. Press Options again and confirm to resume. Pausing leaves your resolver, blocklists and personal rules unchanged. Use **Upstream DNS** to clear a custom resolver separately. Cached answers and established connections can outlive a rollback. A policy change can take a polling interval to reach the worker. Check Overview for configuration errors.

## Start from a game diagnostic

In **Activity → Options**, start a capture, reproduce the problem, then return to the results. Select a row and press Cross. The action menu keeps that selection stable during capture.

![Actions for a simulated redirected lookup](lookups.png)

- **Create or edit redirect** fills in the hostname and, when available, the title reported during the query. A matching exact rule opens for editing. A broader rule stays separate. Check the scope carefully if the title is unknown. A missing title means console-wide scope.
- **Compare with upstream DNS** explicitly sends a separate A or AAAA question to the configured resolver. It may disclose a local hostname to that resolver. It skips protected names, captured denials and names blocked by the current policy. It shows a direct address from the first answer if present. Aliases, chained answers and other record types may have no displayed IP. This is a fresh comparison, not a reconstruction of a previous reply.
- **Block domain** and **Allow domain** open the existing personal rule confirmation. These rules also cover subdomains. A manual allow can override presets. Review the selected action before confirming.
- **Open title profile** opens the matching profile or prepares a new one using the observed ID. A profile still needs a name before saving.

A redirected response shows the destination, rule label or hostname, scope, hit count and relative first and last times. **No address** means a matching rule withheld an unconfigured address family or a service hint. The report stays in memory. The screenshots use simulated data.

## Scope and precedence

All rules apply only to supported DNS requests arriving at netBlocker's local listeners. Whole console means every app requesting the matching name through those listeners. There is no catch-all redirect for every hostname.

A game-specific redirect uses the built-in PS5 foreground detector. The service observes foreground state when a profile uses a title ID or a title-scoped redirect needs it. A low-confidence, invalid or unavailable signal prevents title matching. A different title or missing signal can still match a console-wide rule. Detection is polled, so an early request may precede the title signal. Other apps can query the same name while the game is active. A manual profile timer never impersonates a foreground title.

1. **Block all** denies queries. **Allow all** bypasses redirects and uses the configured resolver. **Filter** evaluates personal rules, presets, lists and the current profile first. A denial ends evaluation.
2. The redirect engine excludes known protected namespaces. The list includes PlayStation, Sony, selected account and payment providers and update infrastructure. The complete finite list is in the reserved array in the routing source. It cannot recognize every third-party sign-in or payment service. Never redirect sensitive endpoints.
3. A matching foreground ID wins over console scope. Within a scope, exact rules win, then the longest matching domain suffix. Subdomain rules include the base name. A temporary test wins an equal-key tie only. Duplicate saved keys are rejected. The review screen warns about overlapping active rules.
4. Other requests use the upstream resolver. **Upstream DNS** accepts a trusted IPv4 or IPv6 server on UDP port 53. Clearing the field restores the current preset. This setting affects all forwarded lookups, including protected names. A custom resolver is a separate trust decision. It does not configure the console network settings.

The reply contains one A or AAAA record with a 10-second TTL. No address is returned for a missing family. HTTPS and SVCB questions for a redirected name receive an empty successful answer to avoid conflicting service hints. Other record types continue upstream. IPv4 loopback, link-local, multicast, unspecified and reserved high ranges are rejected. IPv6 targets must be global unicast or unique local. Forwarded requests and caches may follow different lifetimes.

DNS cannot change a protocol, port, URL path, certificate, account state or game implementation. Use a server compatible with the original protocol and hostname. Direct IP connections, cached lookups, TCP DNS and other resolvers can bypass these rules. Do not rely on DNS overrides for isolation.

## Import and export

Use [the example file](../examples/routes.nbr) as a template. The format is plain ASCII with one entry per line and a final newline. Lines beginning with # are comments.

```text
redirect 0 0 - media.example.org 192.168.1.12 - Home media
redirect 0 0 DEMO00001 lobby.example.org 192.168.1.50 fd00::50 Local game server
```

Fields in order are the keyword, enabled flag, subdomain flag, title ID, hostname, IPv4, IPv6 and an optional label up to 40 characters. A dash omits the title ID or an address. Flags use 0 or 1. At least one address is required.

- Copy a file to `/data/netBlocker/import/routes.nbr` and choose **Import redirects**. The complete file must validate before saving. Entries merge into existing rules and arrive disabled. Enable each one after reviewing it. The limit is 48 saved redirects and 64 KiB per import.
- Choose **Export redirects** to replace `/data/netBlocker/routes-export.nbr`. The export includes saved redirect definitions and their enabled flags. It excludes the test, custom resolver, pause state, diagnostic history and blocklists. Keep it private.
- Desktop tests use the same relative paths under `netBlocker-data`. Back up the entire data directory before downgrading. Older binaries may reject new policy entries.
