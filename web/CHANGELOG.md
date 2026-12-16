# Studio iterations
1. Replaced the old sidebar with a room-scale illustration, a removable-looking temperature slip and a control strip. Added a new brand mark, Pip, tap sequences, notes, room presets and optional sound. The first desktop capture showed the control strip covering the wheels.
2. Moved the character above the strip. Stacked mobile icon labels, tightened the crop, and gave the chart axis enough width for decimal values. Added a threshold line when a baseline exists. Compare draft-home-1440.png, draft-home-360.png and draft-confirmed.png with their finished equivalents.
3. Removed the low-contrast page fade flagged by axe. Added a mobile diary shortcut, optional matching node observations and refusal handling. All five default page scans passed on rerun. Physical testing remains pending.

## Cloudpost Observatory · 15 December 2026

This edition adds four AI-generated illustrations using OpenAI image generation. The daytime treehouse, matching night scene, blank-screen scout based on the supplied robot and Windmill Island postcard are stored in public/art/cloud. The four WebP files total 2,147,796 bytes. The scout screen uses the original OLED frames. All artwork is fictional and changes no hardware state. Tap the telescope, then Keep in diary to save a local postcard. My Room → Little Cottage restores the previous world. Day and night are artwork choices. Auto follows the local clock. The desktop lamp toggles the two. Five Chromium tests passed. Browser tests cover postcard collection, lighting, responsive layouts and the previous isolation checks. The offline manifest now contains 191 URLs.


## Seaside Studio · 15 December 2026

Seaside Studio is the new default. The two scenes, robot and Pip’s Point postcard are original vector drawings authored in code with Codex. Rebuild the day and night SVGs using node tools/tide.mjs. The previous generated illustrations are optional rooms under My Room. The 128×64 OLED frames and sensor logic remain unchanged.

Motion for React (MIT, see MOTION-LICENSE.md) provides spring response and speech bubble movement. CSS animates clouds and boats. Reduced motion removes the interactions’ movement. Reference review included Motion gestures (https://motion.dev/), state transitions (https://rive.app/) and component examples (https://reactbits.dev/). No third-party templates, character files or remote animation players are used.

Five Chromium tests cover the local diary, lamp, telescope, viewport checks, offline reload, isolated demo, simulated stale node, original room selection and default page accessibility scans. This is software verification only.


## Blue prototype
The Seaside Studio body and header mark are now original SVG illustrations based on the owner’s prototype photos. The blue fleece, small tilted top board, jumper leads and wheel treads are illustrative. The lime accent is painted, never a live indicator. The web display applies a cyan color matrix to the original 128×64 frames. No reference photographs are shipped. Other rooms keep their earlier costumes.
