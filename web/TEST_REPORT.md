# Studio verification · 14 December 2026

19 Vitest cases, 18 pytest cases with mock transport and 4 Chromium Playwright tests passed. TypeScript and Vite production build passed. The initial JS bundle is 78.88 kB gzip and the on-demand chart is 123.31 kB gzip. 187 local resources are in the offline manifest. Initial cache population also downloads the chart.

The browser tour covers 360×740, 390×844, 768×1024, 1440×900 and 1920×1080. The multi-page test additionally checks 1280×800. It checks horizontal fit, core controls, room and alarm, touch, local question, notes persistence, CSV download, failure scenarios, simulated network isolation and offline reload. Axe reported no violations in the five tested default demo page states for the selected WCAG A/AA rules. This is an automated sample only.

A mocked live reading with a stale node and a hot room could not show a successful verdict. Test transport covered refused, duplicate, stale, offline and timed-out commands. Enrichment fixtures included mismatched criteria and invalid baseline. No actual device, radiator, tool-free AI service, physical speech, phone OS installation, BLE link or background alarm was tested. Evidence screenshots are browser renders with simulated data.


## Cloudpost Observatory · 15 December 2026

This edition adds four AI-generated illustrations using OpenAI image generation. The daytime treehouse, matching night scene, blank-screen scout based on the supplied robot and Windmill Island postcard are stored in public/art/cloud. The four WebP files total 2,147,796 bytes. The scout screen uses the original OLED frames. All artwork is fictional and changes no hardware state. Tap the telescope, then Keep in diary to save a local postcard. My Room → Little Cottage restores the previous world. Day and night are artwork choices. Auto follows the local clock. The desktop lamp toggles the two. Five Chromium tests passed. Browser tests cover postcard collection, lighting, responsive layouts and the previous isolation checks. The offline manifest now contains 191 URLs.


## Seaside Studio · 15 December 2026

Seaside Studio is the new default. The two scenes, robot and Pip’s Point postcard are original vector drawings authored in code with Codex. Rebuild the day and night SVGs using node tools/tide.mjs. The previous generated illustrations are optional rooms under My Room. The 128×64 OLED frames and sensor logic remain unchanged.

Motion for React (MIT, see MOTION-LICENSE.md) provides spring response and speech bubble movement. CSS animates clouds and boats. Reduced motion removes the interactions’ movement. Reference review included Motion gestures (https://motion.dev/), state transitions (https://rive.app/) and component examples (https://reactbits.dev/). No third-party templates, character files or remote animation players are used.

Five Chromium tests cover the local diary, lamp, telescope, viewport checks, offline reload, isolated demo, simulated stale node, original room selection and default page accessibility scans. This is software verification only.
