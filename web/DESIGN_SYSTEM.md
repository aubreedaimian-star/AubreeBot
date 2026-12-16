# Aubree · The little room

The room is the navigation surface. A paper weather note opens the readings. The clock opens the alarm. The radiator opens the evidence. On a wide display the lamp switches artwork, and on small displays the same choice lives in My Room. Each has a labelled alternative. Pip, the window bird, responds locally. Three touches in five seconds change Aubree’s response.

The original sprout and cat-ear mark uses the physical OLED silhouette. Fraunces carries large measurements, Nunito carries actions and observations. Ink #313f35 on paper #fffaf0, leaf #345b46 for deliberate actions, terracotta #9b482c for time and accents. No live measurements are painted into the artwork. Motion is confined to the character, bird, dust and a brief page shift. Reduced motion freezes them. Day, dusk, night and snow are lighting presets. Automatic mode uses the browser clock.

## Design references and decisions

[Stardew Valley](https://www.stardewvalley.net/) and [Nintendo’s room design](https://animalcrossing.nintendo.com/new-horizons/create/) informed a recurring place with changes over the day. [Tamagotchi](https://tamagotchi-official.com/us/series/original/faq/) and [Finch](https://help.finchcare.com/hc/en-us/articles/37780000231309-Exploring-the-Finch-Home-Page) informed direct care and a quiet daily journal with no streak penalty. [AIBI](https://living.ai/) and [EMO](https://living.ai/emo/) prompted the use of the robot’s own expression vocabulary. [Pokémon Sleep](https://www.pokemonsleep.net/en/sleep/) prompted a clear line between a measured night environment and an unmeasured sleep session.

[Bruno Simon](https://www.bruno-simon.com/) was a useful reference for navigating a world by acting inside it. [The Pop Manifesto on Godly](https://godly.website/website/the-pop-manifesto-520) and [Land-book’s illustration collection](https://land-book.com/design/website/illustration) informed the large picture and restrained chrome. Some gallery detail pages were unavailable, including the Awwwards case page attempted. No game sprites, site code or proprietary reference artwork were used.

The action strip borrows the grouping principle of a physical instrument such as [OP–1 field](https://teenage.engineering/downloads/op-1/field). [Apple motion guidance](https://developer.apple.com/design/human-interface-guidelines/motion), [GSAP media queries](https://gsap.com/docs/v3/GSAP/gsap.matchMedia()/) and [Rive state machines](https://rive.app/docs/editor/state-machine/state-machine) informed stable touch targets, motion preferences and mutually exclusive reactions. CSS, React and original frames cover the needed behavior without a second animation runtime.


## Cloudpost Observatory · 15 December 2026

This edition adds four AI-generated illustrations using OpenAI image generation. The daytime treehouse, matching night scene, blank-screen scout based on the supplied robot and Windmill Island postcard are stored in public/art/cloud. The four WebP files total 2,147,796 bytes. The scout screen uses the original OLED frames. All artwork is fictional and changes no hardware state. Tap the telescope, then Keep in diary to save a local postcard. My Room → Little Cottage restores the previous world. Day and night are artwork choices. Auto follows the local clock. The desktop lamp toggles the two. Five Chromium tests passed. Browser tests cover postcard collection, lighting, responsive layouts and the previous isolation checks. The offline manifest now contains 191 URLs.


## Seaside Studio · 15 December 2026

Seaside Studio is the new default. The two scenes, robot and Pip’s Point postcard are original vector drawings authored in code with Codex. Rebuild the day and night SVGs using node tools/tide.mjs. The previous generated illustrations are optional rooms under My Room. The 128×64 OLED frames and sensor logic remain unchanged.

Motion for React (MIT, see MOTION-LICENSE.md) provides spring response and speech bubble movement. CSS animates clouds and boats. Reduced motion removes the interactions’ movement. Reference review included Motion gestures (https://motion.dev/), state transitions (https://rive.app/) and component examples (https://reactbits.dev/). No third-party templates, character files or remote animation players are used.

Five Chromium tests cover the local diary, lamp, telescope, viewport checks, offline reload, isolated demo, simulated stale node, original room selection and default page accessibility scans. This is software verification only.
