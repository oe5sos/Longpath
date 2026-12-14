# Voice profiles for the channel strip

In the **TX** panel, **Profile** switches the channel strip profile; the buttons below it set the
transmit bandwidth (2.8 to 8.0 kHz). Each profile remembers a bandwidth and sets it when you
choose it. To change it, pick the width you want and then *Save ... Hz in "profile"* in the profile
menu; saving a profile in the channel strip window stores the current width too. **Strip** (left of the profile button) switches the channel strip
on and off; while it is off, a profile changes only the bandwidth.

**Included profiles** (same menu) are copied into your own profiles when you choose one, so you
can change or delete them. They were tuned to one voice and one microphone. Use them as a
starting point.

| Profile | For | Plugins needed |
|---|---|---|
| LP_neu | strong low-end boost | none |
| SSB_2300, SSB_2700 | contest, narrow | none |
| SSB_3000, SSB_3500, SSB_4000 | SSB, wider | TDR Nova |
| SSB_4000_KB2UKA | 4 kHz with scooped mids, after KB2UKA's videos | TDR Nova |
| SSB_4000_KB2UKA_PULTEC | the same with a Pultec-style low end | TDR Nova |
| K1GMM_ATM25 | 4 kHz, after K1GMM's "ATM25 4K" | BlendEQ, ReLife |
| K1GMM_ATM25_STEQ | the same with STEQ as a third plugin, as in K1GMM's chain | BlendEQ, ReLife, STEQ |
| K1GMM_KB2UKA | K1GMM_ATM25_STEQ with KB2UKA's mid cuts at half strength | BlendEQ, ReLife, STEQ |
| K1GMM_HEADSET_3K | 3 kHz headset, after K1GMM's "3K PRO8HE" | BlendEQ, ReLife |

## Getting the plugins (free, Mac only)

The plugins are not part of Longpath. If one is missing, Longpath tells you and offers the
download page.

1. Download the **Mac** version:
   - [BlendEQ, ReLife and STEQ](https://www.patreon.com/analogobsession) (Analog Obsession)
   - [TDR Nova](https://www.tokyodawn.net/tdr-nova/) (Tokyo Dawn Labs)
2. Install it (double-click the installer).
3. Restart Longpath and choose the profile again.

On Windows and Linux Longpath does not load these plugins; the profiles then sound different.

## Credit

The K1GMM profiles use the BlendEQ and ReLife settings K1GMM publishes for download at
<https://kc1egu.wixsite.com/essb-ham-radio/daw-s>. They are not complete copies: K1GMM's chain
also uses Windows-only plugins. The KB2UKA profile is our own approximation of what KB2UKA shows
on YouTube. Neither of them has checked or endorsed these profiles.
