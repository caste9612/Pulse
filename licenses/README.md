# Third-party licenses

Pulse is MIT licensed (see `LICENSE`). It embeds or uses these third-party components:

| Component | License | File |
|---|---|---|
| Barlow, Barlow Condensed (fonts of the Reticle design) | SIL Open Font License 1.1 | `OFL-Barlow.txt` |
| Chakra Petch (font of the Reticle design) | SIL Open Font License 1.1 | `OFL-ChakraPetch.txt` |
| JetBrains Mono (font of the Reticle design) | SIL Open Font License 1.1 | `OFL-JetBrainsMono.txt` |
| Bebas Neue (font, Pulse 1.x only) | SIL Open Font License 1.1 | `OFL-BebasNeue.txt` |
| LibreHardwareMonitorLib | Mozilla Public License 2.0 | [source and license](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) |

From 2.0 the fonts are inside `Pulse2.exe` as resources (in Pulse 1.x they were WPF resources of `Pulse.exe`); the SIL OFL
asks that each copy ship with the copyright notice and the license, which is why these files are installed next to the
executable. LibreHardwareMonitorLib is used by the sensors helper only (`sensors\`), and is shipped there with the
libraries it depends on, each under its own license.
