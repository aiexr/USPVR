"""Rebuild the two original tracks and their KSH charts. Requires NumPy only for editing."""
from pathlib import Path
import numpy as np

RATE = 48000
ROOT = Path(__file__).parent


def compose(name, tempos, chords, theme, level, breaks):
    rng = np.random.default_rng(194)
    duration = sum(240 / bpm for bpm in tempos) + 1.6
    mix = np.zeros(round(duration * RATE))
    chart = [f"title={name}", "artist=USP VR", f"level={level}", f"t={tempos[0]}", "o=0", "--"]

    def sound(when, length, voice, key=0, gain=1):
        start = round(RATE * when)
        t = np.arange(round(RATE * length)) / RATE
        phase = 2 * np.pi * 440 * 2 ** ((key - 69) / 12) * t
        if voice == "kick":
            wave = .76 * np.sin(315*t + 21*(1-np.exp(-41*t))) * np.exp(-12*t)
        elif voice == "snare":
            wave = (.25*np.sin(1170*t) + .19*rng.standard_normal(len(t))) * np.exp(-23*t)
        elif voice == "hat":
            wave = .065*np.diff(rng.standard_normal(len(t)+1))*np.exp(-48*t)
        elif voice == "pad":
            wave = .057*(np.sin(phase*.997)+np.sin(phase*1.003))*np.minimum(t*7,1)
        elif voice == "bass":
            wave = .31*np.tanh(1.5*np.sin(phase)+.48*np.sin(phase*2))*np.exp(-2*t)
        else:
            wave = .24*np.sin(phase + (1.5 if breaks else .78)*np.sin(phase*2)*np.exp(-14*t))
            wave += .052*np.sin(phase*3.01)+.062*np.sin(phase*1.005)
            wave *= np.exp(-5.2*t)
        wave *= np.minimum(1,t*1200) * np.minimum(1,(length-t)*(7 if voice=="pad" else 85))
        mix[start:start+len(t)] += gain*wave

    now = 0
    for bar, bpm in enumerate(tempos):
        if bar and bpm != tempos[bar-1]:
            chart.append(f"t={bpm}")
        beat = 60 / bpm
        root, third = chords[bar % len(chords)]
        quiet = bar < 4 or 16 <= bar < 20
        final = bar == len(tempos)-1
        for note in (root+12, root+third+12, root+19, root+26):
            sound(now, beat*4.3, "pad", note)
        pattern = theme[(bar//2) % len(theme)]
        sweep = bar % 8 in (4,5,6) and not final
        hold = bar % 8 == 3 and not final
        for tick in range(8):
            at = now + tick * beat/2
            if final and tick:
                chart.append("0000|00|--")
                continue
            kick = tick in ((0,3,5) if breaks else (0,2,4,6))
            if kick and (not quiet or tick==0):
                sound(at, .34, "kick")
            if tick in (2,6) and not quiet:
                sound(at, .22, "snare")
            if not quiet or tick%2:
                sound(at, .11 if tick%2 else .05, "hat", gain=1 if tick%2 else .5)
            if tick in ((0,3,5) if breaks else (1,3,5,7)):
                sound(at, beat*(.85 if breaks else .47), "bass", root-(12 if tick!=5 else 0))
            degree = pattern[tick if bar%2==0 else 7-tick]
            pitch = root+24+(0,third,7,10,12,14,19)[degree]
            if not quiet or tick%2==0:
                sound(at, beat*1.2,"lead",pitch)
                sound(at+beat*.75,beat*.95,"lead",pitch,.23)
            bt, fx, vol = list("0000"), list("00"), list("--")
            if final:
                bt = list("1001")
            elif sweep:
                side = (bar//8+bar)%2
                vol[side] = ("P:B:b:P-" if not side else "P:b:B:P-")[tick]
                if tick in (0,2,4,6):
                    bt[2*(1-side)+(tick//2)%2] = "1"
            elif hold and tick<6:
                fx[(bar//8)%2]="1"
                if tick in (0,2,4):
                    bt[2*(1-(bar//8)%2)+tick//4]="1"
            elif not tick%2 or (not quiet and (breaks or tick==3)):
                bt[(degree+bar)%4]="1"
                if not quiet and bar%4==2 and tick in (0,4):
                    fx[tick//4]="2"
            chart.append("|".join(("".join(bt),"".join(fx),"".join(vol))))
        chart.append("--")
        now += beat*4
    (ROOT / (name+".ksh")).write_text("\n".join(chart)+"\n")
    (np.tanh(mix*1.35)*27500).astype("<i2").tofile(ROOT / (name+".pcm"))


compose("Undertow", [96]*16+[144]*16+[96]*4,
        [(38,3),(34,4),(41,4),(36,4)], [(0,2,4,1,3,2,4,5),(4,2,1,3,0,2,1,2)], 7, False)
compose("Switchyard", [174]*48,
        [(40,3),(43,4),(38,4),(36,4),(40,3),(35,3),(36,4),(38,4)],
        [(4,0,1,2,5,4,2,1),(0,2,3,4,6,2,4,1),(1,4,2,0,2,5,4,3),(3,2,0,2,1,4,2,0)], 10, True)
