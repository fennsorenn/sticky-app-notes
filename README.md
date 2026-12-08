# sticky-app-notes

Markdown notes viewer for the seed OS on the Seeed reTerminal Sticky. Shows the
`.md` files in `/Notes` on the device, which the phone companion
(https://fennsorenn.github.io/sticky-companion/) writes over Bluetooth; task
items (`- [ ]`) can be ticked on the device.

Build with [sticky-sdk](https://github.com/fennsorenn/sticky-sdk) next to this
directory: `make` (German) or `make APP_LANG=en`, `make install SLOT=n`,
`make test` for the unit tests. Releases (tags `v*`) carry both language builds
and a `manifest.json` for the device's app installer (Settings > Apps > Get apps).
