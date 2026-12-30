# Upload Untimed Challenges to Nexus Mods

Use the [Untimed Challenges 1.2.0 plug-in](<../mods/release/Untimed Challenges-1.2.0.zip>) for the main download and the [ready-to-paste description](Description.bbcode.txt) for the page.

## 1. Open the existing mod

While signed in, open your published **Untimed Arena Medals** page and choose **Edit mod**. Rename it to **Untimed Challenges**. Keep the existing listing so players receive the update on the page they already use.

| Field | Value |
| --- | --- |
| Game | Horizon Forbidden West |
| Mod name | Untimed Challenges |
| Category | Miscellaneous |
| Short description | Earn Arena medals and Full Stripes at your own pace and finish Melee Pit challenges without a time limit. Set the timing rules and clock separately for each activity in the INI. |

## 2. Fill in General

Set the mod version to **1.2.0**, use your Nexus display name for the author and select **English** for the language. Add **Gameplay** and **Quality of Life** as tags. These are established tags on the game's Miscellaneous listings. [See Gameplay Tweaks and Cheat Menu](https://www.nexusmods.com/horizonforbiddenwest/mods/50?tab=files).

In the full description editor, switch to its **BBCode/source** view. Open the [description text](Description.bbcode.txt), copy everything from the title through the credits, and paste once. Switch back to the visual editor. **Requirements and installation** should be bold and **Native Loader** should be a clickable link. [Nexus staff’s BBCode instructions](https://forums.nexusmods.com/topic/13458901-guidance-to-update-your-bbcode-december-2023/).

## 3. Keep the existing Arena screenshots in Media

The two original screenshots still illustrate the Arena changes. If you need to add them again, use the steps below.

1. Leave **Header** empty unless you want a wide page banner. In the **Images** section immediately below it, click **Add image(s)**.
2. Upload the [fight screenshot](<C:/Users/jackg/.t3/scratch/2026-11-23-i-have-a-copy-of-f92a7ff5/nexus/media/01-From-the-Deep-No-Timer.png>), then the [reward screenshot](<C:/Users/jackg/.t3/scratch/2026-11-23-i-have-a-copy-of-f92a7ff5/nexus/media/02-From-the-Deep-Arena-Medals.png>) as separate gallery images. Both originals fit the 8 MB limit.
3. Look for the white **Thumbnail** badge on the fight image. If it is missing, open **⋮** at the top right of that image’s card and choose the thumbnail option. Leave the reward image in the gallery so readers can open it at full size. [Nexus’s example showing the image menus and Thumbnail badge](https://media.nexusmods.com/6/5/653de2ec-f291-4c8c-832a-bc4cfb5ccbdc.png).

Suggested image titles are **From the Deep — Arena fight with the clock hidden** and **From the Deep — 16 Arena Medals claimed in 08:42.838 against a 03:30 target**.

## 4. Add the download in Files

Upload the [plug-in ZIP](<../mods/release/Untimed Challenges-1.2.0.zip>) as a new version of the existing main file. It serves manual and Vortex users.

| File setting | Value |
| --- | --- |
| File name shown to players | Untimed Challenges |
| File version | 1.2.0 |
| File category | Main files |
| Primary file | Select the 1.2.0 ZIP |
| Mod manager download | Enabled |
| File description | For Steam 1.5.80.0. Replaces Untimed Arena Medals. Includes UntimedArena.ini. Disable the separate Untimed Hunting Ground Stripes mod. Requires Native Loader or DecimaLoader. |

Save the file entry. Keep the **Untimed Arena Medals 1.0.2** standalone installer separate for removal of the old Arena patch. It has no settings or support for the other activities.

### Changelog for 1.2.0

Renamed Untimed Arena Medals to Untimed Challenges. Hunting Grounds trials can now continue past the last cutoff and award Full Stripes for completing the objectives. Melee Pit challenges can continue past the time limit. Each activity has separate Untimed and HideClock switches in UntimedArena.ini. All six switches default to On.

## 5. Add the loader in Requirements

Under **mod-level Nexus requirements**, add **Native Loader** by **ewanhowell5195** for **Horizon Forbidden West**, mod **223**. Paste this into its notes. [Native Loader](https://www.nexusmods.com/horizonforbiddenwest/mods/223?tab=description).

> Optional if you already use DecimaLoader 1.0.0. For a fresh setup, install the Native Loader 1.1 main file. You only need one loader.

Keep this as a mod-level entry and leave the ZIP’s file-level requirements empty. That lets you recommend Native Loader while giving players who already use DecimaLoader accurate instructions. The description also links the game extension for Vortex users. [Nexus’s guide to file-level requirements](https://www.nexusmods.com/news/15591).

## 6. Complete disclosures and permissions

In the AI disclosure control, select **AI-Generated Content** for the plug-in code and **AI Media** for the generated page description. The screenshots are ordinary game captures. Use the following explanation if prompted. [Nexus AI policy](https://help.nexusmods.com/article/180-ai-policy-changes-2026).

> I chose how the challenges and clocks should work. OpenAI Codex wrote the plug-in, tests and description based on my requirements.

In **Permissions**, confirm your choices for redistribution, changes, forks and AI use or training. Choose **Ask Me** for forks or AI use if you want people to contact you first. The loaders and the Vortex extension are credited and linked on the page and distributed separately by their authors. [Nexus permission settings](https://help.nexusmods.com/article/180-ai-policy-changes-2026).

## 7. Preview and publish

Select **Save**, then **View mod**. Check the thumbnail, follow the Native Loader link, and check that **Untimed Challenges** appears under **Main files** with version **1.2.0**. Once Nexus finishes its file scan, open the public Files tab and confirm **Manual download** and **Mod manager download** are both available for the plug-in. [Nexus upload walkthrough](https://www.youtube.com/watch?v=Ncd2LrYfy8s) · [Nexus file scanning](https://help.nexusmods.com/article/128-anti-virus-false-positives).
