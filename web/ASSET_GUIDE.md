# Asset Guide

Companion_Art_Pack_v1.zip remains a legacy reference. aubreebot-assets.zip v2.1 provides the four registered scenes, one blank front master, icons and optional props. The 17 illustrated expressions and seven baked motion groups are separate web concepts. They are not used for firmware playback. Original archives remain intact.

robot_oled_assets_v21.zip supplies 25 clips and 108 original 128×64 frames. See public/oled/manifest.json for every timing. Screen rectangle on the 1024 master is (296,470,421,210). The browser blends the bitmap over the dark screen. CSS moves the whole assembly without moving the button. No frame editing. No calibrated hardware timing comparison.


## Studio edition
New SVG originals in public/mark.svg and public/pip.svg. Room and blank character still use the supplied AubreeBOT v2.1 files. No generated replacement body. Fraunces and Nunito are local Latin variable WOFF2 subsets distributed via Fontsource under SIL OFL 1.1. Both license texts are included alongside the fonts. Check rights to the supplied artwork before external distribution.

## Cloudpost Observatory · 15 December 2026

This edition adds four AI-generated illustrations using OpenAI image generation. The daytime treehouse, matching night scene, blank-screen scout based on the supplied robot and Windmill Island postcard are stored in public/art/cloud. The four WebP files total 2,147,796 bytes. The scout screen uses the original OLED frames. All artwork is fictional and changes no hardware state. Tap the telescope, then Keep in diary to save a local postcard. My Room → Little Cottage restores the previous world. Day and night are artwork choices. Auto follows the local clock. The desktop lamp toggles the two. Five Chromium tests passed. Browser tests cover postcard collection, lighting, responsive layouts and the previous isolation checks. The offline manifest now contains 191 URLs.


## Seaside Studio · 15 December 2026

Seaside Studio is the new default. The two scenes, robot and Pip’s Point postcard are original vector drawings authored in code with Codex. Rebuild the day and night SVGs using node tools/tide.mjs. The previous generated illustrations are optional rooms under My Room. The 128×64 OLED frames and sensor logic remain unchanged.

Motion for React (MIT, see MOTION-LICENSE.md) provides spring response and speech bubble movement. CSS animates clouds and boats. Reduced motion removes the interactions’ movement. Reference review included Motion gestures (https://motion.dev/), state transitions (https://rive.app/) and component examples (https://reactbits.dev/). No third-party templates, character files or remote animation players are used.

Five Chromium tests cover the local diary, lamp, telescope, viewport checks, offline reload, isolated demo, simulated stale node, original room selection and default page accessibility scans. This is software verification only.


## Blue prototype
The Seaside Studio body and header mark are now original SVG illustrations based on the owner’s prototype photos. The blue fleece, small tilted top board, jumper leads and wheel treads are illustrative. The lime accent is painted, never a live indicator. The web display applies a cyan color matrix to the original 128×64 frames. No reference photographs are shipped. Other rooms keep their earlier costumes.
