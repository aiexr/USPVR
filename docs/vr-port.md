# VR port notes

Base: [Drewol/unnamed-sdvx-clone](https://github.com/Drewol/unnamed-sdvx-clone), commit `6c3a33f9c66460f13934df034dca7ae3f9a130f9` on upstream `develop`. The original README and full source history are preserved in Git.

## First playable slice

- Feed six independent digital inputs and two analog twist lanes into the judgment engine. Measure each controller's rotation relative to a calibrated neutral orientation using quaternions, and track its signed twist around a configurable local axis.
- Drive judgments from the audio playback clock, not the headset frame rate. Keep chart parsing, simulation, controller input, audio effects, and rendering separate so the same timestamped input can be replayed without a headset.
- Use a simple stereo note highway and raycast menus for the first OpenXR build. Follow with configurable placement, distinct haptics, and end-to-end latency calibration. Treat standalone headsets and multiplayer as follow-up work.

## References to inspect before implementation

- **USC:** KSH parsing, laser interpolation, judgments, scoring, and real-time effects.
- **Dialfall:** commits `3739bfa2` and `1643e7e2` are local references for audio-clocked input, shared judgments, and hold/tick/slam scoring. No Dialfall changes were merged into this repo.
- **osu!lazer and osu!framework:** timing, replay, beatmap handling, and UI architecture. **McEngine:** VR rendering and interaction approaches. These are references, not added dependencies. Check each project's license before bringing in code.
