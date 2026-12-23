# Playing USP VR

## Launch and navigate

In the headset's app library, open **Unknown Sources** and select **USP VR**. Use both Touch controllers or try [hand tracking](#hand-tracking) in Arcade.

| Menu action | Control |
| --- | --- |
| Point and select | Aim with the right controller and pull the right trigger |
| Move through choices | Flick the left stick up or down for one row, or hold to scroll |
| Select the highlighted choice | Press A |
| Go back | Press B |
| Pause or resume a song | Press Menu on the left controller |

Reverse the stick to change direction immediately. Let it return to center after opening a menu. Going back highlights the item you came from.

<img src="images/songs.png" width="680" alt="Song select showing the chart radar and local scores">

## Add songs

Launch USP VR once to create its songs folder. In SideQuest’s file manager, copy your USC `songs` folder into `Android/data/dev.uscvr.rhythm/files/` on the headset. If you already opened the headset’s `songs` folder, you can drop your packs or the whole folder there. USP VR searches all subfolders.

With ADB, run this from your USC installation directory.

```sh
adb push songs /sdcard/Android/data/dev.uscvr.rhythm/files/
```

Restart USP VR or choose **Get Songs → Scan folder**, then **Play**. Each difficulty appears separately, ordered by level within a title. Identical chart files appear once. If a chart is missing, **Scan folder** rereads all the chart headers and reports how many files it skipped.

Use music and charts you have permission to play.

- **Import files** opens the system picker if one is installed. Select one ZIP, or select the KSH, audio and optional jacket together. Keep the original folder structure inside a ZIP. Multiple difficulties can share one audio file.
- **My songs** opens the same library as **Play**. Keep a backup outside the app before uninstalling.

USP VR reads UTF-8 and Windows-31J `.ksh` files. Song titles and artist names can mix Japanese and Latin text. The search keyboard uses Latin letters and numbers.

The first `m=` entry must point to the main audio file relative to the chart. Backslashes and shared audio paths like `..\Audio\song.ogg` work inside the songs folder. Absolute paths, links and paths outside the library are skipped. Unpack ZIPs before copying them over USB. USC’s score database, collections, challenges and separate FX recordings aren’t imported.

Keep the file named by `jacket=` with the chart. PNG, JPEG, WebP and BMP images up to 8 MiB are supported. If you used an older build’s file picker, import the ZIP or select all three files again to add missing art.

Try Ogg Vorbis or 16-bit WAV. Other audio depends on the headset decoder. Each chart can be up to 2 MiB and its audio up to 96 MiB and ten minutes. ZIPs can expand to 192 MiB. Local scores and speed overrides follow the chart file’s contents, so editing a chart starts a new record.

BT, FX, holds, lasers, offsets, tempo changes and measure signatures are supported. Chart tilt controls track roll. Other camera commands, custom effect definitions and stops are ignored.

## Song search

Choose **Play** and scroll one song at a time with either thumbstick. The arrows below the list turn a page of five songs or folders. Pause on a song to hear its preview. The KSH fields `po=` and `pl=` set the start and duration in milliseconds. Without those fields, the first ten seconds loop. Moving to another song cancels the previous selection. Each song appears once. Select it with **A** or the right trigger. A song with one matching chart opens directly.

For songs with multiple charts, point at a level on the right or move the stick sideways and press **A**. The best score and radar follow the selected chart. Choose **Continue** to open it. **More** cycles through additional levels when there are more than four. **B** returns to the list.

**Folders** shows each pack’s chart count and previews up to three titles. A chart at `songs/Pack A/Track/exh.ksh` appears in **Pack A**. Loose songs go under **Imports**. Choose **All folders** to browse everything again.

Select the star beside the song title on the right to favorite it. Difficulties with the same title and artist share a star. **Favorites** filters the current list. Select it again to see the rest. Stars stay on the headset between sessions.

Select **Search** above the list or the magnifying glass beside a chart title to open the keyboard. Point and pull the right trigger to type, or move between keys with the stick and press **A**. The keyboard searches title, artist and difficulty as you type. Use **#+=** for symbols.

Type Japanese titles or artist names in romaji. For example, `tokyo` and `toukyou` both find `東京`. The original text stays on screen. Local search uses chart readings when available and an offline dictionary that can miss unusual kanji readings, especially names.

Choose **Sort & filter** to adjust the list while you browse. Choose **Done** or press **B** to return to the song details.

- **All songs** cycles through unplayed, played, cleared and played without a clear.
- **All levels** cycles through level ranges.
- **Sort** cycles through title, artist, level, BPM, best score and play count. Select **Ascending** to reverse the order.

Choose **Done** or press **B** to hide the keyboard and browse matches. **Clear filters** resets the query, folder and filters without removing any stars.

<img src="images/search.png" width="680" alt="Searching by title with the in-game keyboard">

## Tutorial

Choose **Tutorial** to play a 50-second chart. Follow the captions above the track for BT, FX, chords and holds. The game then switches through Wrist, Dial, Arc, Point and Knob. Each change gives you two seconds to rest your hands before the next pair of lasers.

Press **Menu** on the left controller to pause, restart or return home. The tutorial leaves your laser mode and local scores alone.

## Display and track tilt

**Arcade** is on by default. Uncheck it below the main menu logo for **Immersive**. Aim and pull the right trigger, or flick the left stick left and press **A**. Flick right to return to **Play**.

**Settings → Display → View** controls the same setting. Move the left stick sideways on **Track tilt** to adjust the slope from −8° to +8° in 2° steps. The strike line stays in place. **Track roll** banks the lanes with lasers and KSH tilt cues. Roll is limited to 16° in Arcade and 8° in Immersive. Turn it off for a steady track. **Chain height** moves the chain counter up or down in five steps in either view. Your display settings persist between sessions.

In Arcade, adjust **Screen** from 68 to 100 cm with the left stick or the − and + controls. The monitor starts 76 cm from your initial eye position. Look down in **Display** to see the deck. **Deck distance** moves the front edge between 21 and 37 cm from you. **Deck height** raises or lowers it in 2 cm steps. The buttons and their touch targets move together, independently of the monitor.

**Settings → Display → Refresh rate** applies to both views. Leave it on **Auto** to let Quest choose, or use the left stick or − and + to request a supported rate from 72 to 120 Hz. Your choice is saved immediately. **Active display** shows the rate Quest is using. The game can render fewer frames per second than the display refreshes.

The score sits at the upper right, with a vertical gauge alongside the lanes. BPM and note speed appear at the upper left. A white flash with cyan and pink edges marks SUPER, gold marks CRITICAL, blue marks NEAR and red marks ERROR on the affected button lane. Use Touch, hand tracking or a bound gamepad to play.

<img src="images/arcade-hud.png" width="680" alt="Arcade view showing the side gauge, score, BPM and speed">

## Hand tracking

Experimental in **Arcade**. Enable hand tracking on your Quest, put both controllers down and bring your hands into view. Point with your right hand and pinch your thumb and index finger to select. Pinch with your left hand to go back.

Your left glove has cyan fingertips and your right glove has pink ones. A gray fingertip means the headset is estimating its position and the finger cannot press a key.

**Settings → Controller input → Finger presses** controls fingertip input. It starts on and can stay on with a USB controller connected. Turning it off leaves menu pinches available.

Tap the four white BT keys and the two orange FX keys with your fingertips. BT lights blue and FX lights red. Hold your finger down for a long note. Lift it clear of the key to tap again. Press the amber button above the BT row to pause. The deck is virtual, so keep the area in front of you clear.

In **Dial** or **Knob**, leave **Finger presses** on to turn the cabinet knobs during play. Use your left hand on cyan and right on pink. Grip the rim with your thumb and index finger or drag one fingertip around it. The knob lights up on contact. Turn clockwise to move right, then lift to regrip. You can still use the selected gesture above the deck.

Tracking loss can interrupt a hold or pause the chart. Pick up your Touch controllers for haptics or for Immersive play.

## USB gamepad

Experimental. Use HID joystick mode for analog knobs. Each knob needs its own wrapping axis in the −1 to +1 range.

1. Connect the controller to the Quest in gamepad mode. Use Touch to open **Settings → Controller input → Bind gamepad**.
2. Press BT-A through BT-D, FX-L, FX-R and START as prompted. Turn only the indicated knob clockwise until the prompt changes. Press **B** on Touch to cancel.
3. Use BT-A and BT-D to move up and down, BT-B and BT-C to adjust values, START to select or pause, and FX-L to go back. If a knob turns backward, change **VOL-L** or **VOL-R** to **Reversed** in Controller input.

Hold **START** and turn **VOL-L** during play to change note speed for that chart. Tap and release **START** to pause. Turn either knob to scroll the pause menu and press **START** to select.

**Buttons** and **Lasers** each switch between Touch and Gamepad. For example, use Gamepad for BT and FX with Touch for Arc. Set both to Touch for the tutorial.

**Analog sens.** scales knob movement from 0.05× to 20.00×. Start at 1.00× and watch VOL-L and VOL-R while turning each knob. Raise **Analog dead zone** from zero if the markers drift. Hold left or right for repeated adjustments. These values persist independently of Touch wrist range.

<img src="images/controller.png" width="680" alt="Controller input menu with independent button and laser sources, sensitivity and dead zone">

Connect the same controller before launching or resuming USP VR to restore your bindings and input choices. Switching to Touch keeps the saved bindings. If the prompts never advance, Quest may not be passing through the inputs. If Quest detects a keyboard, the binding screen accepts D, F, J, K, C, M and Enter. Press **A** on Touch at the knob prompt to keep those buttons and use Touch for lasers. Mouse movement and keyboard directions cannot bind as analog knobs.

## Local scores

Choose **Scores** on song select. Point at a run to see its laser mode, assist, note speed, playback rate, gauge and judgments. Pull the trigger to keep that run selected. Scroll with either stick or use **Newer** and **Older**. Press **B** to return.

<img src="images/scores.png" width="680" alt="Local score details for a simulated play">

Results compare the run with your previous best. The first run starts from zero. **BEST** on song select shows the updated record and **LAST** shows the difference from your most recent run. Changing laser assist or speed keeps the same record.

## Practice

1. Open a chart and choose **Practice**. Hold the right trigger and drag across the timeline to hear the part you want. The bars show BT and FX starts per beat. You can also move the left stick sideways to step by one second.
2. Select **Playback speed** and use **−** or **+** to change the rate in 5% steps from 50% to 150%. Pitch changes with speed. With the stick, press **A** to advance to the next control.
3. Choose **Start practice**. Four clicks lead into the selected position. **Menu → Restart** repeats from there. **Menu → Practice** lets you change the position or speed.

The timeline starts at the first beat after the count-in. Practice runs leave your score history and personal best untouched.

<img src="images/practice.png" width="680" alt="Practice starting 18 seconds into Elise at 80% playback speed">

## Note speed

During play, press **Menu** on the left Touch controller and choose **Note speed**. The song stops while the preview scrolls. Move the left stick sideways or select the arrows to adjust scroll speed from 0.5× to 16.0× in 0.1× steps. The default is 4.0×, which shows two beats at the current BPM. The music and judgment windows stay fixed.

- **Set for this chart** saves an override for this chart.
- **Set for all charts** changes the default and clears all chart overrides.
- **Cancel**, **B** or **Menu** discards the change.

To change the default while keeping overrides, use **Settings → Note speed**.

<img src="images/speed.png" width="680" alt="Note speed preview with a pending change to 4.2×">

## Song select

In **Play**, point at a chart or highlight it with either thumbstick. Its skill radar appears beside the list. USP VR calculates all six estimates from the chart, including for imported songs.

**Notes** and **Peak** measure average and peak button density. **Tsumami** measures laser time. **One-hand** counts button starts during a single laser, and **Hand-trip** counts those on the laser hand’s side. **Tricky** counts fast repeats and timing changes.

1. On the song screen, aim at a laser mode and pull the right trigger, or press **X** to cycle through the five modes. The dot marks the active style. The cyan and pink rings follow your controllers.
2. Try the movements described below. Rest your hands comfortably and select **Play**.
3. Play the opening buttons after the four-beat count-in. The first lasers arrive at **18 seconds**. Follow cyan with your left hand and pink with your right.
4. At **34 seconds**, watch for buttons and lasers together. Keep tracing while you hit the notes.

<img src="images/ready.png" width="680" alt="Elise with Arc selected">

The four main lanes are arranged from left to right. Gold notes use the FX buttons.

| Lane | Left outer | Left inner | Right inner | Right outer | Left FX | Right FX |
| --- | --- | --- | --- | --- | --- | --- |
| Control | Left grip | Left trigger | Right trigger | Right grip | X | A |

Touch controllers give a short click on selection. During play, taps, the start of a hold and laser contact pulse the corresponding hand. USB gamepad rumble is unavailable.

Hold long notes through the end. In Immersive, track progress and note speed appear at the upper left. Your score is at the upper right, with the vertical gauge below. The chain count and judgment appear on the track. The white gauge marker shows the 70% clear threshold.

**SUPER** appears for BT and FX taps within ±20.8 ms. Other precise taps earn **CRITICAL** for the same points. **NEAR** earns partial credit. **ERROR** is a miss.

Results count taps under **CHIP**, hold ticks under **LONG** and laser ticks under **TSUMAMI**. Successful hold and laser ticks count as SUPER. The timing bars split CRITICAL, NEAR and ERROR by early and late taps. A tap that times out counts as late. Missed hold and laser ticks have no timing direction. Older scores keep their original totals.

## Laser controls

On the chart screen, scroll through **Lasers** with either stick and press **A** to select a style. Flick the left stick left from the list to return to **Play**. In **Settings**, move the stick sideways on the laser row or press **A** to cycle. Both screens share the same setting.

- **Wrist** uses the angle of each wrist to set the laser position. Roll back to neutral to return to the center.
- **Dial** (default) reads how far and in which direction you roll each wrist. The white dot can turn all the way around.
- **Arc** tracks your hands. In Arcade, slide each hand left and right. In Immersive, follow the height of each ribbon as well. On fast turns, swipe in the direction of the ribbon for extra reach.
- **Point** uses both controllers as pointers. Aim left at cyan and right at pink where each ribbon meets the white line. No button is needed for tracing. Keep the triggers and grips free for notes.
- **Knob** turns each laser like a tabletop knob. Keep your hands in place and twist around a vertical axis. Looking down, turn clockwise to move right or counterclockwise to move left.

Select **Settings → Laser assist** and move the left stick sideways to adjust it in 10% steps. The default is 100%. Higher settings make it easier to catch and hold a laser. At 0% in Arc and Point, the marker follows your hand or aim without snapping.

In Arc and Point, a nearby ribbon glows. With assist on, your marker snaps onto it with a short pulse. A **diamond** beside the ribbon means you're holding it. Follow the arrow as it changes direction. The diamond disappears as soon as you release, even if the ribbon is still close enough to glow.

To change where you aim, choose **Settings**, select the **Point** tile, then flick the left stick sideways on **Laser Height**. The white line and ribbons move together in 5 cm steps, up to 15 cm above or below the default. **Reset Height** restores the original position.

## Recenter and adjust comfort

Open **Settings → Menu comfort** to preview the menus from your seated or standing position. Select **Distance** (145–195 cm) or **Scale** (90–110%), then flick the left stick sideways or point at **−** or **+** and pull the right trigger. **Save** keeps the preview. **Cancel** or **B** restores the previous view. **Reset preview** returns to 165 cm and 100% until you save or cancel. These controls do not move the note highway.

Dial and Knob read relative turns and need no centering. For Wrist, Arc or Point, rest both hands comfortably and **click either thumbstick** or press **Y** once. Both controllers pulse and **Hands centered** appears briefly with a cyan and pink bar. This works on the song screen, during play and while paused. The song and score carry on without restarting.

Arc aligns both hands to the same strike line. Point keeps your aim and selected laser height. Centering does not move the menus or change your laser mode. Start preserves a center you set in the preview.

If controller tracking drops, the song pauses with your score and combo intact. Bring both controllers back into view before resuming or recentering. Select **Resume** or press **B**. If you're holding a long note, keep holding it and press **B** after tracking returns. If B was already down, release it first.

With just one controller tracked, you can still choose **Restart** or **Song select**. Use the right pointer and trigger, or the left stick and **X**.

**Settings** also controls wrist range, dead zone and laser mode.

### Calibrate audio timing

Choose **Settings → Calibrate timing → Start metronome**. Listen for four clicks, then tap **A** once per click for eight beats. Release A between taps. If fewer than six taps agree, try again.

Review the suggested offset. Negative values compensate for early taps; positive values compensate for late taps. **Apply offset** saves the offset. **B** cancels without changing your offset. To remove a correction, choose **Reset to zero → Apply offset**. You can also flick the left stick sideways on **Calibrate timing** to adjust manually in 10 ms steps.
