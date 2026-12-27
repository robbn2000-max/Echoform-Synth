"""Sound recipes of the CELL factory library.

Every recipe is a hand-designed patch with musically chosen ranges. `make_library.py` draws a few
well-spread variants from each recipe, renders them through the plug-in, sets their level and
drops everything that is too close to another sound.

Values: a number is fixed, (lo, hi) is a linear range, L(lo, hi) a logarithmic one, [a, b, c] a choice.
"""

class L(tuple):
    def __new__(cls, a, b): return super().__new__(cls, (a, b))

SINE, TRI, SAW, SQR = 0.0, 0.25, 0.5, 0.75
LP12, LP24, BP, HP, NOTCH = 0, 1, 2, 3, 4
KLASSIK, OBERTON, FORMANT, PWM, SYNC, FMBELL, DIGITAL, SPEKTRAL = range(8)
POLY, MONO, LEGATO = 0, 1, 2
# note values of the LFO / delay: 1/1 1/2 1/2. 1/2T 1/4 1/4. 1/4T 1/8 1/8. 1/8T 1/16 1/16. 1/16T 1/32
D1, D2, D2D, D2T, D4, D4D, D4T, D8, D8D, D8T, D16, D16D, D16T, D32 = range(14)

DRY = dict(reverbMix=0, delayMix=0, chorusMix=0)
R = []

def rec(cat, noun, genres, n, note, hold, tags, **p):
    R.append(dict(cat=cat, noun=noun, genres=genres.split('|'), n=n, note=note, hold=hold, tags=tags, p=p))

def oneshot(d, **k):
    """drum envelope: decays on its own, a short key press does not cut it"""
    out = dict(ampA=0.001, ampD=d, ampS=0, ampR=('mul', 'ampD', 1.5), velSens=0.6, drift=0.05, fltKey=0, reverbMix=0)
    out.update(k); return out

# ------------------------------------------------------------------------------------------- KICK
# oscillator A = body, oscillator B = noise that the mod envelope fades in for the first milliseconds (beater)
def kick(d, **k):
    out = oneshot(d, oscAWave=SINE, oscBNoise=1.0, oscMix=0, mixEnv=(0.15, 0.4), modA=0.001, modD=L(0.006, 0.02), modS=0,
                  fltMode=LP12, cutoff=L(5000, 14000), reso=0.1, fltEnv=0)
    out.update(k); return out
rec('Kick', 'Kick', 'Hip-Hop|Boom Bap', 9, 36, .25, 'rund warm', **kick((.28, .5), oscASemi=[-5, -4, -3], dropAmt=(10, 18), dropTime=L(.012, .03), fltDrive=(.15, .45), cutoff=L(1800, 5000)))
rec('Kick', 'Kick', 'Trap|Drill', 10, 36, .25, 'hart druckvoll', **kick((.3, .6), oscASemi=[-5, -4, -2, 0], dropAmt=(18, 32), dropTime=L(.012, .028), fltDrive=(.35, .8), mixEnv=(.25, .5)))
rec('Kick', 'Kick', 'House|UK Garage', 8, 36, .25, 'rund club', **kick((.25, .42), oscASemi=[-5, -4, -3], dropAmt=(14, 24), dropTime=L(.014, .035), fltDrive=(.1, .4), cutoff=L(3500, 9000)))
rec('Kick', 'Kick', 'Techno', 9, 36, .3, 'tief treibend', **kick((.35, .7), oscASemi=[-7, -5, -4], dropAmt=(16, 30), dropTime=L(.02, .05), dropCurve=(1, 1.6), fltDrive=(.35, .9), cutoff=L(1500, 7000), reverbMix=(0, .14), reverbSize=(.4, .8), reverbDamp=.8))
rec('Kick', 'Kick', 'EDM|Future Bass', 8, 36, .25, 'modern punch', **kick((.28, .45), oscASemi=[-4, -3, -2], dropAmt=(26, 36), dropTime=L(.012, .026), dropCurve=(1, 1.5), fltDrive=(.3, .65), mixEnv=(.3, .55)))
rec('Kick', 'Kick', 'Drum and Bass|Dubstep', 9, 36, .2, 'kurz hart', **kick((.16, .3), oscASemi=[-2, 0, 2], dropAmt=(20, 34), dropTime=L(.01, .022), fltDrive=(.35, .75), mixEnv=(.3, .55)))
rec('Kick', 'Hardkick', 'Hardstyle', 9, 36, .35, 'verzerrt lang', **kick((.5, .95), oscAWave=(0, .2), oscASemi=[-2, 0, 2, 4], dropAmt=(24, 36), dropTime=L(.03, .075), dropCurve=(1, 1.4), fltDrive=(.85, 1), fmAmount=(0, .1), cutoff=L(2500, 9000), reso=(.1, .4)))
rec('Kick', 'Kick', 'Lo-Fi|Boom Bap', 7, 36, .2, 'dumpf staubig', **kick((.2, .36), oscASemi=[-4, -2, 0], oscAWave=(0, .15), dropAmt=(7, 14), dropTime=L(.012, .03), fltDrive=(.25, .6), cutoff=L(500, 1500), oscANoise=(0, .06)))
rec('Kick', 'Tieftöner', 'Cinematic|Ambient', 6, 33, .5, 'riesig tief', **kick((.9, 1.8), oscASemi=[-3, 0], dropAmt=(8, 20), dropTime=L(.03, .09), fltDrive=(.2, .6), cutoff=L(700, 3000), reverbMix=(.25, .45), reverbSize=(.7, .95)))
rec('Kick', 'Analogkick', 'Synthwave|Pop|House', 7, 36, .3, 'analog retro', **kick((.3, .6), oscASemi=[-5, -3], oscAWave=(.05, .25), dropAmt=(8, 16), dropTime=L(.02, .05), fltDrive=(.05, .3), cutoff=L(2500, 8000), reverbMix=(0, .1)))

# ------------------------------------------------------------------------------------------- SNARE
# tone (A) first, noise tail (B): the mod envelope moves the mix from tone to noise
def snare(d, **k):
    out = oneshot(d, oscAWave=(.1, .3), oscBNoise=1.0, oscMix=(.55, .8), mixEnv=(-.6, -.3), modA=.001, modD=L(.04, .12), modS=0,
                  dropAmt=(4, 10), dropTime=L(.008, .02), fltMode=LP12, cutoff=L(6000, 15000), reso=.1, fltEnv=0, fxWidth=(0, .3))
    out.update(k); return out
rec('Snare', 'Snare', 'Trap|Hip-Hop', 10, 55, .15, 'knackig hell', **snare((.13, .26), fltMode=HP, cutoff=L(160, 420), fltDrive=(.15, .5), reverbMix=(0, .14), reverbSize=(.2, .5)))
rec('Snare', 'Snare', 'Drill', 7, 57, .15, 'trocken hart', **snare((.09, .18), fltMode=HP, cutoff=L(220, 600), fltDrive=(.3, .7), oscMix=(.6, .85)))
rec('Snare', 'Snare', 'Boom Bap|Lo-Fi', 9, 52, .15, 'staubig dumpf', **snare((.14, .28), cutoff=L(1600, 4500), fltDrive=(.3, .7), oscMix=(.45, .7), reverbMix=(0, .1), reverbDamp=.8))
rec('Snare', 'Snare', 'Drum and Bass', 9, 55, .15, 'peitschend', **snare((.12, .22), oscAWave=(.15, .35), dropAmt=(7, 14), cutoff=L(9000, 17000), fltDrive=(.35, .75), reverbMix=(.02, .14), reverbSize=(.2, .45)))
rec('Snare', 'Snare', 'Dubstep|EDM', 9, 54, .2, 'riesig breit', **snare((.22, .42), dropAmt=(8, 16), cutoff=L(9000, 18000), fltDrive=(.45, .85), burstHits=[1, 1, 2, 3], burstTime=(6, 11), reverbMix=(.1, .28), reverbSize=(.45, .7), fxWidth=(.2, .6)))
rec('Snare', 'Snare', 'Future Bass|Pop', 7, 57, .15, 'modern poliert', **snare((.16, .3), fltMode=HP, cutoff=L(180, 420), fltDrive=(.1, .4), burstHits=[1, 2, 3], burstTime=(7, 12), reverbMix=(.08, .2), fxWidth=(.2, .5)))
rec('Snare', 'Snare', 'Synthwave|Pop', 7, 52, .3, 'gated 80er', **snare((.35, .6), dropAmt=(5, 10), cutoff=L(5000, 11000), fltDrive=(.2, .5), reverbMix=(.25, .45), reverbSize=(.5, .8)))
rec('Snare', 'Snare', 'Techno|House', 7, 55, .12, 'maschinell', **snare((.08, .18), oscAWave=(0, .2), fltMode=BP, cutoff=L(900, 2600), reso=(.1, .4), fltDrive=(.2, .6)))
rec('Snare', 'Rimshot', 'Trap|R&B|Afro & Dancehall|House', 9, 72, .06, 'holzig kurz', **snare(L(.025, .07), oscAWave=(.15, .5), oscASemi=[0, 3, 5, 8], oscMix=(.2, .45), mixEnv=(.1, .4), modD=L(.004, .012), dropAmt=(2, 8), fltMode=BP, cutoff=L(1100, 2800), reso=(.3, .65), fltDrive=(.2, .6)))
rec('Snare', 'Besen', 'Lo-Fi|R&B', 5, 55, .15, 'weich gewischt', **snare((.18, .34), oscMix=(.85, .97), mixEnv=(-.25, -.1), ampA=L(.004, .02), fltMode=BP, cutoff=L(1800, 4200), reso=(.05, .2)))

# ------------------------------------------------------------------------------------------- CLAP
def clap(d, **k):
    out = oneshot(d, oscANoise=1.0, oscMix=0, fltMode=BP, cutoff=L(900, 2300), reso=(.25, .5), burstHits=[3, 4, 5], burstTime=(7, 13), fltDrive=(.1, .5),
                  fltEnv=(0, .12), modD=.06, modS=0, fxWidth=(.2, .6))
    out.update(k); return out
rec('Clap', 'Clap', 'Trap|Hip-Hop', 9, 60, .1, 'knackig', **clap((.1, .24), reverbMix=(0, .12), reverbSize=(.2, .4)))
rec('Clap', 'Clap', 'House|Techno', 9, 60, .1, 'club analog', **clap((.16, .36), cutoff=L(1000, 1900), reverbMix=(.06, .22), reverbSize=(.3, .6)))
rec('Clap', 'Clap', 'EDM|Future Bass|Pop', 8, 60, .15, 'breit groß', **clap((.2, .42), cutoff=L(1200, 3200), reso=(.05, .3), reverbMix=(.15, .32), reverbSize=(.4, .7), fxWidth=(.5, 1)))
rec('Clap', 'Clap', 'Lo-Fi|Boom Bap', 6, 60, .1, 'staubig', **clap((.09, .2), cutoff=L(650, 1300), fltDrive=(.4, .8), fxWidth=(0, .2)))
rec('Clap', 'Snap', 'R&B|Trap|Pop', 8, 60, .05, 'finger kurz', **clap(L(.025, .07), cutoff=L(1700, 3400), reso=(.55, .8), burstHits=[1, 2], burstTime=(9, 18), reverbMix=(.05, .2)))
rec('Clap', 'Clap', 'Drill|UK Garage', 6, 60, .08, 'trocken eng', **clap((.06, .14), cutoff=L(1300, 2600), burstHits=[2, 3], burstTime=(6, 10), fltDrive=(.3, .7), fxWidth=(0, .3)))
rec('Clap', 'Publikum', 'Cinematic|Pop', 4, 60, .3, 'viele hände', **clap((.4, .8), burstHits=6, burstTime=(18, 34), cutoff=L(1100, 2000), reso=(.1, .3), reverbMix=(.25, .4), reverbSize=(.6, .85), fxWidth=(.7, 1)))

# ------------------------------------------------------------------------------------------- HI-HAT / BECKEN
# clangorous spectrum from pulse waves with inharmonic FM, plus noise, high-passed
def metal(d, **k):
    out = oneshot(d, oscAWave=(.7, .95), oscAOct=[1, 2], oscBWave=(.6, .9), oscBOct=[2, 3], oscBSemi=[1, 3, 6, 8, 10], oscBFine=(-60, 60), oscMix=(.2, .5),
                  fmAmount=(.55, .95), oscANoise=(.25, .7), fltMode=HP, cutoff=L(5500, 9500), reso=(.05, .3))
    out.update(k); return out
rec('Hi-Hat', 'Hat', 'Trap|Drill|Hip-Hop', 12, 60, .03, 'geschlossen scharf', **metal(L(.02, .06)))
rec('Hi-Hat', 'Hat', 'House|Techno|UK Garage', 9, 60, .03, 'geschlossen club', **metal(L(.03, .08), cutoff=L(6500, 11000), oscANoise=(.5, .85)))
rec('Hi-Hat', 'Hat', 'Lo-Fi|Boom Bap', 7, 60, .03, 'geschlossen dumpf', **metal(L(.025, .07), fltMode=BP, cutoff=L(4000, 7000), reso=(.1, .35), fltDrive=(.2, .6)))
rec('Hi-Hat', 'Open Hat', 'Trap|Hip-Hop|Drill', 9, 60, .2, 'offen', **metal((.18, .5), cutoff=L(5500, 9000)))
rec('Hi-Hat', 'Open Hat', 'House|Techno|EDM|Trance', 9, 60, .15, 'offen offbeat', **metal((.14, .34), cutoff=L(6500, 10500), oscANoise=(.5, .8), fxWidth=(0, .3)))
rec('Hi-Hat', 'Pedal Hat', 'Drum and Bass|Boom Bap|R&B', 6, 60, .05, 'getreten', **metal((.05, .11), ampA=L(.002, .008), cutoff=L(4500, 7500), oscANoise=(.3, .55)))
rec('Hi-Hat', 'Chiphat', 'Synthwave|EDM|Hip-Hop', 5, 72, .04, 'digital', **metal(L(.02, .07), oscAWave=1.0, fmAmount=(.8, 1), oscANoise=(0, .15), cutoff=L(4000, 8000)))
rec('Becken', 'Crash', 'EDM|Pop|Cinematic', 9, 60, .5, 'lang hell', **metal((1.4, 3.2), oscANoise=(.45, .8), cutoff=L(3200, 6500), fltEnv=(-.12, 0), modD=1.0, reverbMix=(.1, .25), fxWidth=(.3, .8)))
rec('Becken', 'Ride', 'Drum and Bass|House|Techno', 8, 60, .3, 'ping', **metal((.6, 1.4), oscANoise=(.08, .3), fmAmount=(.4, .7), cutoff=L(4200, 7500), reso=(.2, .5), fxWidth=(0, .3)))
rec('Becken', 'Splash', 'Pop|Trap|Hip-Hop', 6, 60, .3, 'kurz', **metal((.4, .8), oscANoise=(.4, .7), cutoff=L(4500, 7500), fxWidth=(.2, .5)))
rec('Becken', 'China', 'Dubstep|Drum and Bass|Hardstyle', 6, 60, .3, 'aggressiv', **metal((.6, 1.3), oscAWave=(.85, 1), fmAmount=(.85, 1), oscANoise=(.2, .5), cutoff=L(2600, 4800), reso=(.2, .5), fltDrive=(.4, .8)))
rec('Becken', 'Gong', 'Cinematic|Ambient', 6, 48, 1, 'tief lang', **metal((3, 6), oscAWave=(0, .2), oscAOct=[0, 1], oscBWave=(0, .15), oscBOct=[0, 1], fmAmount=(.35, .6), fmEnv=(-.2, .1), oscANoise=(0, .05), fltMode=LP12, cutoff=L(1500, 4500), ampA=(.002, .03), reverbMix=(.2, .4), reverbSize=.85))

# ------------------------------------------------------------------------------------------- PERCUSSION
rec('Percussion', 'Tom', 'Pop|Drum and Bass|Synthwave|Cinematic', 9, 45, .3, 'rund stimmbar', **oneshot((.25, .6), oscAWave=(0, .25), oscBNoise=1, oscMix=(0, .06), mixEnv=(.1, .35), modD=L(.006, .02), modS=0, dropAmt=(3, 9), dropTime=L(.03, .1), cutoff=L(1500, 6000), fltDrive=(.1, .5), fltKey=.5, reverbMix=(0, .2)))
rec('Percussion', 'Conga', 'Afro & Dancehall|House|Lo-Fi', 8, 57, .15, 'handtrommel', **oneshot((.12, .3), oscAWave=(.1, .3), oscBNoise=1, oscMix=.03, mixEnv=(.15, .3), modD=L(.004, .01), modS=0, dropAmt=(1.5, 5), dropTime=L(.01, .03), fltMode=LP12, cutoff=L(1200, 3000), reso=(.2, .5), fltKey=.6, reverbMix=(0, .1)))
rec('Percussion', 'Logdrum', 'Afro & Dancehall|House', 9, 45, .35, 'amapiano fm', **oneshot((.35, .8), oscAWave=SINE, oscBWave=SINE, oscBOct=[0, 1], oscBSemi=0, oscBFine=0, oscMix=0, fmAmount=(.05, .2), fmEnv=(.25, .55), modD=(.05, .16), modS=0, dropAmt=(0, 6), dropTime=.02, fltDrive=(.2, .7), cutoff=L(1500, 5000), fltKey=.5, voiceMode=LEGATO, glide=(.03, .1)))
rec('Percussion', 'Woodblock', 'Hip-Hop|Afro & Dancehall|Pop', 7, 76, .05, 'holz', **oneshot(L(.03, .09), oscAWave=(0, .3), oscBWave=0, oscBSemi=[5, 7, 9], oscMix=(.1, .4), fmAmount=(0, .3), fltMode=BP, cutoff=L(900, 2200), reso=(.4, .7), fltKey=.8, dropAmt=(0, 3), dropTime=.006))
rec('Percussion', 'Cowbell', 'Trap|Hip-Hop|House|Hardstyle', 8, 72, .15, 'glocke phonk', **oneshot((.12, .4), oscAWave=(.65, .8), oscBWave=(.65, .8), oscBSemi=[6, 7], oscBFine=(-40, 20), oscMix=(.4, .6), fltMode=BP, cutoff=L(900, 2400), reso=(.2, .5), fltDrive=(.2, .8), fltKey=.8))
rec('Percussion', 'Shaker', 'Afro & Dancehall|House|R&B|Lo-Fi', 8, 60, .06, 'körnig', **oneshot((.05, .13), oscANoise=1, oscMix=0, ampA=(.008, .035), fltMode=BP, cutoff=L(4500, 9500), reso=(.1, .5), fxWidth=(0, .3)))
rec('Percussion', 'Metallschlag', 'Techno|Drum and Bass|Dubstep|Cinematic', 9, 62, .15, 'industriell', **oneshot((.1, .5), oscAWave=(0, .4), oscBWave=(0, .3), oscBOct=[0, 1, 2], oscBSemi=[1, 3, 6, 8, 11], oscBFine=(-45, 45), oscMix=(0, .3), fmAmount=(.35, .8), fmEnv=(.1, .5), modD=(.03, .15), modS=0, fltMode=BP, cutoff=L(700, 3500), reso=(.1, .4), reverbMix=(0, .22), fltDrive=(.1, .6)))
rec('Percussion', 'Claves', 'Afro & Dancehall|House|Hip-Hop', 5, 88, .05, 'hell kurz', **oneshot(L(.03, .08), oscAWave=(0, .12), oscMix=0, fltKey=1, cutoff=8000, dropAmt=(0, 1.5), dropTime=.004, reverbMix=(.02, .15)))
rec('Percussion', 'Glitch', 'Techno|Dubstep|Future Bass', 8, 67, .08, 'digital zufall', **oneshot((.05, .16), oscAType=1, oscATable=[DIGITAL, SPEKTRAL, SYNC], oscAWave=(0, 1), waveEnv=(-.8, .8), pitchEnv=(-.6, .6), modD=(.02, .1), modS=0, fmAmount=(.1, .6), oscMix=0, fltMode=[BP, HP, LP12], cutoff=L(800, 5000), reso=(.2, .6)))
rec('Percussion', 'Zap', 'Synthwave|Trap|Drum and Bass', 6, 60, .1, 'laser trommel', **oneshot((.08, .25), oscAWave=(0, .3), oscMix=0, dropAmt=(24, 36), dropTime=L(.02, .06), cutoff=L(3000, 10000), fltDrive=(0, .4)))
rec('Percussion', 'Triangel', 'Trap|Pop|R&B', 5, 84, .3, 'silbrig', **oneshot((.4, 1.2), oscAWave=0, oscBWave=0, oscBOct=1, oscBSemi=[5, 8, 9], oscBFine=(-30, 30), oscMix=(.3, .5), fmAmount=(.05, .25), fltMode=HP, cutoff=L(1500, 3500), reverbMix=(.05, .2)))

# ------------------------------------------------------------------------------------------- 808
def s808(d, **k):
    out = dict(oscAWave=SINE, oscBNoise=1, oscMix=0, mixEnv=(.05, .25), modA=.001, modD=L(.005, .012), modS=0, ampA=.001, ampD=d, ampS=0, ampR=(.12, .3),
               dropAmt=(5, 18), dropTime=L(.012, .05), fltMode=LP12, cutoff=L(1200, 6000), reso=.1, fltEnv=0, fltKey=.3, fltDrive=(.1, .5),
               voiceMode=LEGATO, glide=(.05, .12), velSens=.4, drift=0, bendRange=12, reverbMix=0)
    out.update(k); return out
rec('808', '808', 'Trap|Hip-Hop', 12, 36, 1.2, 'rund lang', **s808((1.6, 3.5)))
rec('808', '808', 'Trap|Drill', 12, 36, 1.0, 'verzerrt hart', **s808((1.2, 2.8), oscAWave=(0, .15), fltDrive=(.6, 1), dropAmt=(10, 24), cutoff=L(2000, 8000), mixEnv=(.15, .35)))
rec('808', '808', 'Drill|UK Garage', 9, 36, .8, 'gleitend', **s808((1.0, 2.2), glide=(.12, .3), fltDrive=(.35, .8), dropAmt=(3, 12), cutoff=L(1000, 4000)))
rec('808', '808', 'Trap|Hip-Hop|Afro & Dancehall', 8, 36, .4, 'kurz punch', **s808((.4, .8), dropAmt=(12, 26), fltDrive=(.25, .7)))
rec('808', '808', 'R&B|Lo-Fi|Pop', 8, 36, 1.0, 'weich warm', **s808((1.2, 2.6), dropAmt=(1, 6), fltDrive=(0, .25), cutoff=L(350, 1100), mixEnv=(0, .06), oscAWave=(0, .2)))
rec('808', '808', 'Trap|Hardstyle|Dubstep', 8, 36, 1.0, 'brachial', **s808((1.2, 2.6), oscAWave=(.1, .35), fltDrive=(.85, 1), fmAmount=(.02, .1), oscBNoise=0, oscBWave=SINE, oscBSemi=0, oscBFine=0, mixEnv=0, cutoff=L(1600, 6000), reso=(.1, .35), dropAmt=(12, 26)))
rec('808', '808', 'Trap|Cinematic', 6, 36, 1.5, 'mit sub-oktave', **s808((2.5, 5), subLevel=(.15, .4), fltDrive=(.2, .6), reverbMix=(0, .1)))

# ------------------------------------------------------------------------------------------- BASS
def bass(**k):
    out = dict(fltMode=LP24, voiceMode=LEGATO, glide=(0, .05), ampA=.003, ampD=.6, ampS=.8, ampR=(.06, .16), oscBSemi=0, oscBFine=(3, 9), modA=.001, modS=(0, .2), modR=.15,
               fltKey=.5, velSens=.4, drift=.1, reverbMix=0)
    out.update(k); return out
rec('Bass', 'Subbass', 'Hip-Hop|Dubstep|Drum and Bass|UK Garage', 7, 36, .7, 'rein tief', **bass(oscAWave=(0, .22), oscMix=0, fltMode=LP12, cutoff=L(200, 700), fltEnv=0, fltDrive=(0, .3), ampS=1))
rec('Bass', 'Leiterbass', 'Hip-Hop|R&B|Synthwave|Pop', 9, 36, .5, 'analog fett', **bass(oscAWave=(.45, .75), oscBWave=(.45, .75), oscBOct=[-1, 0], oscMix=(.3, .55), subLevel=(0, .35), cutoff=L(180, 600), reso=(.15, .45), fltEnv=(.25, .5), modD=(.12, .4), fltDrive=(.15, .5)))
rec('Bass', 'Acid', 'Techno|House|Trance', 9, 36, .25, '303 quietschig', **bass(oscAWave=[SAW, SQR], oscMix=0, cutoff=L(160, 500), reso=(.72, .92), fltEnv=(.35, .65), modD=(.12, .35), fltDrive=(.3, .85), glide=(.05, .1), ampS=.6, delayMix=(0, .15)))
rec('Bass', 'Pluckbass', 'House|EDM|UK Garage|Pop', 9, 36, .2, 'kurz knackig', **bass(oscAWave=(.4, .8), oscBWave=(.4, .8), oscBOct=[-1, 0, 1], oscMix=(.25, .5), ampS=0, ampD=(.2, .5), cutoff=L(200, 700), reso=(.1, .4), fltEnv=(.35, .65), modD=(.06, .2), fltDrive=(.1, .5)))
rec('Bass', 'FM-Bass', 'House|Techno|Future Bass|UK Garage', 10, 36, .3, 'fm gummi', **bass(oscAWave=SINE, oscBWave=(0, .2), oscBOct=[0, 1], oscBSemi=[0, 0, 7], oscBFine=0, oscMix=0, fmAmount=(.12, .35), fmEnv=(.15, .5), modD=(.08, .3), fltMode=LP12, cutoff=L(1200, 5000), fltEnv=0, fltDrive=(.1, .5), ampS=(.3, .8)))
rec('Bass', 'Growl', 'Dubstep|Drum and Bass', 12, 36, 1.0, 'aggressiv sprechend', **bass(oscAType=1, oscATable=[FORMANT, SPEKTRAL, DIGITAL], oscAWave=(.1, .6), oscAWarpMode=[0, 1, 2, 3], oscAWarp=(.1, .5), waveEnv=(.2, .7), oscBWave=SINE, oscBOct=[0, 1], oscMix=.15, fmAmount=(.15, .5), subLevel=(.1, .35), modA=(.05, .3), modD=(.2, .7), modS=.2, cutoff=L(900, 3500), reso=(.2, .5), fltEnv=(.1, .4), fltDrive=(.5, 1), lfoSync=1, lfoDiv=[D8, D8T, D16], lfoFilter=(.1, .4), ampS=1))
rec('Bass', 'Wobble', 'Dubstep|UK Garage', 10, 36, 1.5, 'lfo tempo', **bass(oscAWave=(.45, .85), oscBWave=(.45, .85), oscMix=(.3, .5), uniVoices=[1, 3], uniDetune=(.2, .4), subLevel=(.15, .35), cutoff=L(300, 900), reso=(.25, .6), fltEnv=0, lfoSync=1, lfoDiv=[D4, D4T, D8, D8T, D16], lfoWave=[0, 1, 2], lfoFilter=(.45, .85), fltDrive=(.3, .8), ampS=1))
rec('Bass', 'Neurobass', 'Drum and Bass|Dubstep', 10, 36, 1.2, 'dreckig bewegt', **bass(oscAType=1, oscATable=[SYNC, SPEKTRAL, PWM], oscAWave=(.2, .7), oscAWarpMode=[1, 2, 5], oscAWarp=(.1, .6), oscBWave=SAW, oscBFine=(8, 20), oscMix=(.2, .45), fmAmount=(.05, .3), uniVoices=[1, 2, 3], uniDetune=(.3, .5), fltMode=[LP24, NOTCH, BP], cutoff=L(500, 2200), reso=(.3, .7), lfoRate=L(.4, 3), lfoFilter=(.2, .5), fltDrive=(.6, 1), subLevel=(.2, .4), ampS=1))
rec('Bass', 'Donk', 'Hardstyle|House|EDM', 6, 40, .12, 'bounce', **bass(oscAWave=(0, .15), oscBWave=0, oscBOct=1, oscBFine=0, oscMix=0, fmAmount=(.1, .3), fmEnv=(.4, .8), modD=(.03, .08), ampS=0, ampD=(.14, .3), fltMode=LP12, cutoff=L(2500, 7000), fltEnv=0, dropAmt=(0, 7), dropTime=.012, fltDrive=(.2, .6)))
rec('Bass', 'Orgelbass', 'House|UK Garage', 7, 36, .3, 'rave orgel', **bass(oscAType=1, oscATable=OBERTON, oscAWave=(.1, .4), oscBWave=SINE, oscBOct=1, oscBFine=0, oscMix=(.2, .45), ampS=(.2, .6), ampD=(.2, .5), fltMode=LP12, cutoff=L(1200, 4000), fltEnv=(0, .2), modD=.08))
rec('Bass', 'Retrobass', 'Synthwave|Pop|Trance', 8, 36, .2, 'arpeggio 80er', **bass(oscAWave=(.45, .7), oscBWave=(.45, .7), oscBOct=[0, 1], oscBFine=(5, 12), oscMix=(.4, .5), cutoff=L(350, 1200), reso=(.1, .35), fltEnv=(.2, .45), modD=(.1, .25), ampS=.4, chorusMix=(0, .3)))
rec('Bass', 'Zupfbass', 'Lo-Fi|R&B|Boom Bap|Afro & Dancehall', 8, 36, .4, 'natürlich gezupft', **bass(oscAWave=(.15, .4), oscBWave=0, oscBFine=0, oscMix=(.3, .6), fmAmount=(0, .12), ampS=0, ampD=(.7, 1.6), ampR=.12, fltMode=LP12, cutoff=L(300, 900), fltEnv=(.2, .45), modD=(.08, .25), drift=.2))

# ------------------------------------------------------------------------------------------- REESE
rec('Reese', 'Reese', 'Drum and Bass|UK Garage', 12, 36, 1.5, 'dunkel schwebend', **bass(oscAWave=SAW, oscBWave=SAW, oscBFine=(14, 30), oscMix=(.4, .55), uniVoices=[2, 3, 4], uniDetune=(.4, .65), uniWidth=(.2, .6), cutoff=L(250, 900), reso=(.05, .3), fltEnv=0, lfoRate=L(.1, .6), lfoFilter=(0, .2), subLevel=(.15, .35), fltDrive=(.2, .6), ampS=1, ampR=.2))
rec('Reese', 'Reese', 'Dubstep|Techno|Trap', 9, 36, 1.5, 'breit böse', **bass(oscAWave=(.5, .7), oscBWave=(.5, .7), oscBFine=(18, 38), oscMix=.5, uniVoices=[4, 5, 7], uniDetune=(.5, .8), uniWidth=(.6, 1), cutoff=L(700, 2600), reso=(.1, .4), fltEnv=0, lfoRate=L(.1, 1), lfoFilter=(.1, .3), subLevel=(.2, .4), fltDrive=(.5, .95), ampS=1, ampR=.25))
rec('Reese', 'Reese', 'Hip-Hop|Trap|R&B', 7, 36, 1.2, 'weich rollend', **bass(oscAWave=(.35, .5), oscBWave=(.35, .5), oscBFine=(8, 18), oscMix=.5, uniVoices=[1, 2], uniDetune=(.4, .6), uniWidth=.3, cutoff=L(180, 480), fltEnv=(0, .15), modD=.5, subLevel=(.1, .3), ampS=1, ampR=.2))
rec('Reese', 'Hoover', 'Hardstyle|Techno|Trance', 7, 45, .9, 'rave sirene', **bass(oscAWave=(.6, .85), oscBWave=SAW, oscBOct=[-1, 1], oscBFine=(10, 25), oscMix=(.35, .5), uniVoices=[5, 7], uniDetune=(.6, .85), uniWidth=.8, cutoff=L(3000, 9000), fltEnv=0, pitchEnv=(.15, .4), modD=(.1, .3), modS=0, ampS=1, chorusMix=(.3, .6), reverbMix=(.05, .2), glide=.1))

# ------------------------------------------------------------------------------------------- LEAD
def lead(**k):
    out = dict(voiceMode=LEGATO, glide=(.02, .08), ampA=.004, ampD=.6, ampS=.85, ampR=(.12, .35), oscBSemi=0, oscBFine=(4, 10), modA=.002, modS=.2, modR=.2, fltKey=.6, velSens=.4,
               lfoRate=(4.8, 6), lfoDelay=(.25, .6), reverbMix=(.08, .22), delayMix=(.05, .22), delayDiv=[D8, D8D, D4], delayFb=(.2, .4))
    out.update(k); return out
rec('Lead', 'Supersaw', 'EDM|Trance|Future Bass|Hardstyle', 10, 72, .6, 'breit strahlend', **lead(voiceMode=POLY, glide=0, oscAWave=SAW, oscBWave=SAW, oscBOct=[0, 1], oscMix=(.2, .4), uniVoices=7, uniDetune=(.5, .8), uniWidth=(.8, 1), fltMode=LP12, cutoff=L(5000, 14000), fltEnv=(0, .2), modD=.4))
rec('Lead', 'Monolead', 'Hip-Hop|R&B|Synthwave', 9, 72, .6, 'gfunk pfeifend', **lead(oscAWave=(0, .5), oscMix=(0, .2), cutoff=L(1800, 6000), reso=(.1, .4), fltEnv=(0, .2), modD=.3, glide=(.06, .16), lfoPitch=(.25, .45)))
rec('Lead', 'Sync-Lead', 'Synthwave|EDM|Techno', 8, 67, .7, 'schreiend', **lead(oscAWave=SAW, oscAWarpMode=1, oscAWarp=(.15, .6), oscBWave=SAW, oscMix=(.1, .35), cutoff=L(3500, 10000), reso=(.1, .4), fltEnv=(.1, .35), modD=(.3, .9), lfoPitch=(.15, .3), fltDrive=(.2, .6)))
rec('Lead', 'Chiplead', 'Pop|EDM|Hip-Hop', 7, 72, .4, '8bit', **lead(oscAWave=(.72, .95), oscMix=0, cutoff=L(6000, 16000), fltEnv=0, drift=0, glide=(0, .03), lfoPitch=(0, .4), ampR=.08, reverbMix=(0, .1)))
rec('Lead', 'Hardlead', 'Hardstyle|Techno|EDM', 8, 72, .5, 'verzerrt', **lead(oscAWave=(.45, .7), oscBWave=SAW, oscBSemi=[0, 7], oscMix=(.3, .5), uniVoices=[5, 7], uniDetune=(.45, .7), cutoff=L(3000, 9000), reso=(.1, .35), fltDrive=(.6, 1), fltEnv=(0, .2), modD=.2, reverbMix=(.15, .3)))
rec('Lead', 'FM-Lead', 'Trap|Drill|Future Bass', 8, 72, .4, 'glasig digital', **lead(oscAWave=SINE, oscBWave=(0, .25), oscBOct=[0, 1, 2], oscBSemi=[0, 7], oscBFine=(-4, 4), oscMix=0, fmAmount=(.15, .4), fmEnv=(.05, .35), modD=(.15, .5), fltMode=LP12, cutoff=L(3500, 12000), fltEnv=0, lfoPitch=(0, .3)))
rec('Lead', 'Flötenlead', 'Trap|Drill|Lo-Fi|Afro & Dancehall', 8, 74, .6, 'hauchig', **lead(oscAWave=(.02, .25), oscANoise=(.04, .14), oscMix=0, ampA=(.02, .06), fltMode=LP12, cutoff=L(1800, 5000), fltEnv=(.05, .2), modD=.12, lfoPitch=(.2, .4), lfoAmp=(.05, .2), reverbMix=(.15, .3)))
rec('Lead', 'Vocal-Lead', 'Future Bass|EDM|Dubstep', 9, 67, .6, 'vokal', **lead(oscAType=1, oscATable=FORMANT, oscAWave=(0, 1), waveEnv=(-.6, .6), oscBWave=SAW, oscMix=(0, .15), modA=(.03, .15), modD=(.2, .6), uniVoices=[1, 3, 5], uniDetune=(.3, .55), fltMode=LP12, cutoff=L(3500, 9000), fltEnv=0, lfoPitch=(.1, .3)))
rec('Lead', 'Trancelead', 'Trance|EDM', 7, 72, .35, 'gezupft euphorisch', **lead(voiceMode=POLY, glide=0, oscAWave=SAW, oscBWave=(.5, .8), oscBOct=1, oscMix=(.2, .4), uniVoices=[5, 7], uniDetune=(.45, .7), uniWidth=.9, cutoff=L(900, 2800), fltEnv=(.3, .5), modD=(.2, .4), ampS=.5, reverbMix=(.2, .35), delayMix=(.15, .3)))

# ------------------------------------------------------------------------------------------- PLUCK
def pluck(d, **k):
    out = dict(ampA=.001, ampD=d, ampS=0, ampR=('mul', 'ampD', 1.0), oscBSemi=0, oscBFine=(3, 9), modA=.001, modD=(.08, .3), modS=0, modR=.2, fltKey=.6, velSens=.6,
               reverbMix=(.08, .25), delayMix=(.05, .28), delayDiv=[D8, D8D, D16D], delayFb=(.2, .45))
    out.update(k); return out
rec('Pluck', 'Pluck', 'House|EDM|Trance', 11, 67, .2, 'klar rhythmisch', **pluck((.25, .7), oscAWave=(.45, .75), oscBWave=(.4, .8), oscBOct=[0, 1], oscMix=(.25, .5), uniVoices=[1, 3, 5], uniDetune=(.3, .55), fltMode=LP24, cutoff=L(300, 900), reso=(.1, .4), fltEnv=(.4, .65)))
rec('Pluck', 'Pluck', 'Trap|Drill|Hip-Hop', 10, 67, .3, 'dunkel melodisch', **pluck((.5, 1.4), oscAWave=(.05, .45), oscBWave=(0, .3), oscBOct=[0, 1], oscMix=(.2, .5), fmAmount=(0, .2), fmEnv=(0, .3), fltMode=LP12, cutoff=L(600, 2200), fltEnv=(.15, .4), reverbMix=(.18, .35)))
rec('Pluck', 'Marimba', 'Afro & Dancehall|House|Pop|Trap', 8, 67, .2, 'holz warm', **pluck((.3, .8), oscAWave=SINE, oscBWave=SINE, oscBOct=2, oscBFine=0, oscMix=(.03, .12), mixEnv=(.15, .35), fmAmount=(0, .12), modD=(.03, .07), fltMode=LP12, cutoff=L(1800, 6000), fltEnv=0, delayMix=(0, .15)))
rec('Pluck', 'Kalimba', 'Lo-Fi|Afro & Dancehall|R&B', 7, 72, .3, 'daumenklavier', **pluck((.6, 1.4), oscAWave=(0, .1), oscBWave=0, oscBOct=2, oscBSemi=[5, 6, 8], oscBFine=(-20, 20), oscMix=.04, mixEnv=(.1, .25), modD=(.03, .1), fmAmount=(0, .1), fltMode=LP12, cutoff=L(2500, 7000), fltEnv=0))
rec('Gitarre', 'Saite', 'Lo-Fi|R&B|Ambient|Hip-Hop', 9, 60, .4, 'gezupft gitarre', **pluck((.9, 2.2), oscAWave=(.35, .55), oscBWave=(.6, .9), oscMix=(.1, .4), fltMode=LP12, cutoff=L(350, 1100), fltEnv=(.3, .5), modD=(.15, .45), oscANoise=(0, .02), drift=.2, delayMix=(0, .15)))
rec('Pluck', 'Glaspluck', 'Future Bass|Pop|Ambient', 8, 74, .25, 'glasig', **pluck((.4, 1.1), oscAWave=SINE, oscBWave=SINE, oscBOct=[1, 2], oscBSemi=[0, 7], oscBFine=(-6, 6), oscMix=(.05, .3), fmAmount=(.1, .3), fmEnv=(.1, .4), modD=(.06, .25), fltMode=LP12, cutoff=L(5000, 14000), fltEnv=0, reverbMix=(.2, .4), fxWidth=(.1, .5)))
rec('Pluck', 'Wavepluck', 'Techno|Drum and Bass|Dubstep', 8, 62, .2, 'metallisch', **pluck((.25, .7), oscAType=1, oscATable=[DIGITAL, SPEKTRAL, SYNC, PWM], oscAWave=(.2, .8), waveEnv=(-.6, .6), oscMix=(0, .2), fltMode=LP12, cutoff=L(700, 2500), reso=(.1, .5), fltEnv=(.2, .5), delayMix=(.1, .3)))

# ------------------------------------------------------------------------------------------- KEYS
def keys(**k):
    out = dict(ampA=.002, ampD=(1.2, 3), ampS=(0, .25), ampR=(.2, .5), oscBSemi=0, oscBFine=0, modA=.001, modD=(.2, .8), modS=0, modR=.3, fltKey=.6, velSens=.7, fltMode=LP12,
               reverbMix=(.08, .22), lfoRate=(3.5, 6), drift=.12)
    out.update(k); return out
rec('Keys', 'E-Piano', 'R&B|Lo-Fi|Hip-Hop|Pop', 11, 60, .7, 'elektrisch warm', **keys(oscAWave=SINE, oscBWave=SINE, oscBOct=[0, 0, 1], oscMix=(0, .1), fmAmount=(.08, .22), fmEnv=(.1, .35), cutoff=L(1200, 4500), fltEnv=(0, .2), lfoAmp=(0, .35), chorusMix=(.1, .5), fltDrive=(0, .3)))
rec('Keys', 'Tine', 'R&B|Pop|Synthwave', 8, 64, .7, 'fm glocke', **keys(oscAWave=SINE, oscBWave=SINE, oscBOct=3, oscMix=0, fmAmount=(.03, .1), fmEnv=(.12, .3), modD=(.06, .3), cutoff=L(4000, 12000), fltEnv=0, chorusMix=(.2, .5)))
rec('Orgel', 'Orgel', 'House|R&B|Pop|Hip-Hop', 9, 60, .6, 'zugriegel', **keys(oscAType=1, oscATable=OBERTON, oscAWave=(.08, .45), oscBWave=(0, .1), oscBOct=[1, 2], oscBSemi=[0, 7], oscMix=(.15, .4), subLevel=(0, .35), ampS=1, ampR=(.05, .12), cutoff=L(2500, 9000), fltEnv=0, lfoPitch=(0, .25), lfoRate=(5.5, 6.8), lfoAmp=(0, .2), chorusMix=(.1, .5), velSens=.2))
rec('Keys', 'Clavinet', 'Hip-Hop|R&B|Boom Bap', 7, 55, .3, 'funky', **keys(oscAWave=(.82, .96), oscBWave=(.6, .85), oscMix=(.1, .3), ampD=(.6, 1.3), ampR=.08, fltMode=BP, cutoff=L(700, 1800), reso=(.1, .4), fltEnv=(.15, .4), modD=(.1, .25), fltDrive=(.1, .5), reverbMix=(0, .1)))
rec('Keys', 'Staubpiano', 'Lo-Fi|Boom Bap|Ambient', 8, 60, .7, 'verstimmt', **keys(oscAWave=(.15, .35), oscBWave=(0, .25), oscBFine=(6, 16), oscBOct=[0, 1], oscMix=(.3, .5), oscANoise=(0, .02), cutoff=L(500, 1500), fltEnv=(.15, .3), drift=(.4, .9), lfoPitch=(.15, .35), lfoRate=(.6, 1.6), fltDrive=(.1, .4)))
rec('Keys', 'Housepiano', 'House|EDM|Trance|UK Garage', 7, 60, .3, 'hell rave', **keys(oscAWave=(.35, .55), oscBWave=(.6, .85), oscBOct=[0, 1], oscBFine=(2, 7), oscMix=(.2, .4), ampD=(.7, 1.6), ampS=0, cutoff=L(1400, 4000), fltEnv=(.2, .4), modD=(.12, .4), reverbMix=(.1, .25)))
rec('Keys', 'Cembalo', 'Trap|Cinematic|Hip-Hop', 5, 64, .5, 'barock', **keys(oscAWave=(.85, .97), oscBWave=.9, oscBOct=1, oscMix=(.25, .5), ampD=(1, 2), ampS=0, fltMode=HP, cutoff=L(250, 700), reverbMix=(.1, .3)))

# ------------------------------------------------------------------------------------------- GLOCKEN
def bell(d, **k):
    out = dict(oscAWave=SINE, oscBWave=SINE, oscBOct=[1, 2], oscBSemi=[5, 7, 9], oscBFine=(-25, 25), oscMix=(.05, .3), fmAmount=(.12, .4), fmEnv=(.05, .3), ampA=.001, ampD=d, ampS=0,
               ampR=('mul', 'ampD', .8), modD=(.2, .8), modS=0, fltMode=LP12, cutoff=L(4000, 13000), fltEnv=0, fltKey=.5, velSens=.6, drift=.05, reverbMix=(.15, .35), reverbSize=(.5, .85))
    out.update(k); return out
rec('Glocken', 'Glocke', 'Trap|Drill|Hip-Hop', 11, 72, .4, 'melodisch dunkel', **bell((1.2, 3), oscBSemi=[0, 5, 7], oscBFine=(-8, 8), cutoff=L(2500, 7000)))
rec('Glocken', 'Glockenspiel', 'Pop|Future Bass|Lo-Fi', 8, 79, .3, 'kindlich hell', **bell((.6, 1.6), oscBOct=2, oscBSemi=[0, 7], oscBFine=(-6, 6), fmAmount=(.08, .22)))
rec('Glocken', 'Kristall', 'Ambient|Cinematic|Trance', 8, 76, .6, 'eisig', **bell((2, 5), oscAType=1, oscATable=FMBELL, oscAWave=(.1, .8), waveEnv=(-.3, .3), fmAmount=(0, .2), fxWidth=(.3, .8), reverbMix=(.3, .5), delayMix=(.1, .25)))
rec('Glocken', 'Kirchenglocke', 'Cinematic|Trap', 7, 50, 1, 'groß tief', **bell((3, 6), oscBOct=1, oscBSemi=[3, 8, 9], oscBFine=(-40, 40), fmAmount=(.25, .5), oscMix=(.1, .35), subLevel=(.05, .2), reverbMix=(.3, .5), reverbSize=.9))
rec('Glocken', 'Spieluhr', 'Lo-Fi|Trap|Cinematic', 7, 81, .3, 'zart unheimlich', **bell((.9, 2), oscBOct=[2, 3], oscBSemi=0, oscBFine=(-15, 15), fmAmount=(.03, .15), oscMix=(.1, .3), drift=(.3, .8), lfoPitch=(0, .2), lfoRate=.9))
rec('Glocken', 'Vibraphon', 'R&B|Lo-Fi|Ambient', 7, 67, .8, 'weich pulsierend', **bell((2, 4), oscBOct=2, oscBSemi=0, oscBFine=0, fmAmount=(0, .1), oscMix=(.05, .18), cutoff=L(2500, 6000), lfoAmp=(.3, .7), lfoRate=(3.5, 6)))
rec('Glocken', 'Steeldrum', 'Afro & Dancehall|Pop|House', 6, 69, .3, 'karibisch', **bell((.5, 1.1), oscAWave=(.05, .2), oscBOct=1, oscBSemi=0, oscBFine=(-12, 12), fmAmount=(.12, .28), fmEnv=(.1, .3), dropAmt=(.3, 1), dropTime=.03))

# ------------------------------------------------------------------------------------------- PAD
def pad(**k):
    out = dict(ampA=L(.25, 1.4), ampD=2, ampS=.85, ampR=(1.2, 3.2), oscBSemi=0, oscBFine=(5, 13), modA=(.8, 2.5), modD=(2, 5), modS=.4, modR=2, fltKey=.4, velSens=.3, fltMode=LP12, drift=(.2, .5),
               lfoRate=L(.08, .5), chorusMix=(.2, .6), reverbMix=(.25, .45), reverbSize=(.65, .92), fxWidth=(.1, .5))
    out.update(k); return out
rec('Pad', 'Warmpad', 'Ambient|R&B|Lo-Fi|Hip-Hop', 10, 60, 2.2, 'warm analog', **pad(oscAWave=(.35, .6), oscBWave=(.35, .6), oscMix=(.4, .55), uniVoices=[1, 3], uniDetune=(.35, .55), cutoff=L(500, 1700), fltEnv=(.05, .25), lfoFilter=(0, .12)))
rec('Pad', 'Trancepad', 'Trance|EDM|Future Bass', 8, 60, 1.8, 'breit strahlend', **pad(oscAWave=SAW, oscBWave=SAW, oscBOct=[0, 1], oscMix=(.3, .45), uniVoices=7, uniDetune=(.5, .75), uniWidth=1, cutoff=L(2000, 6500), fltEnv=(.05, .2), ampA=L(.1, .5)))
rec('Pad', 'Glaspad', 'Ambient|Cinematic|Pop', 8, 67, 2.2, 'luftig hell', **pad(oscAWave=(0, .2), oscBWave=0, oscBOct=[1, 2], oscBSemi=[0, 7], oscBFine=(2, 7), oscMix=(.2, .45), fmAmount=(.03, .18), cutoff=L(3500, 10000), fltEnv=0, delayMix=(.05, .2)))
rec('Pad', 'Wanderpad', 'Ambient|Techno|Cinematic', 10, 57, 3.5, 'sich verändernd', **pad(oscAType=1, oscATable=[SPEKTRAL, PWM, OBERTON, FORMANT], oscAWave=(0, .4), waveEnv=(.3, .8), modA=(2, 4), oscBWave=(.3, .5), oscMix=(.15, .4), uniVoices=[1, 3, 5], uniDetune=(.3, .55), cutoff=L(900, 3500), lfoFilter=(.05, .25)))
rec('Pad', 'Dunkelpad', 'Trap|Drill|Drum and Bass|Techno', 9, 52, 2.2, 'düster', **pad(oscAWave=(.4, .7), oscBWave=(.4, .8), oscBOct=[-1, 0], oscBSemi=[0, 0, 7], oscMix=(.35, .5), cutoff=L(280, 900), reso=(.1, .4), fltEnv=(0, .2), lfoFilter=(.05, .2), subLevel=(0, .2)))
rec('Pad', 'Retropad', 'Synthwave|Pop', 8, 60, 1.8, 'chorus 80er', **pad(oscAWave=(.65, .85), oscBWave=(.45, .6), oscMix=(.35, .55), cutoff=L(1100, 3200), fltEnv=(.05, .25), chorusMix=(.5, .85), ampA=L(.08, .5), lfoRate=(.3, .9)))
rec('Pad', 'Schwebepad', 'Future Bass|Ambient|Lo-Fi', 7, 64, 2, 'verstimmt träumend', **pad(oscAWave=(.1, .35), oscBWave=(.1, .5), oscBFine=(10, 20), oscMix=.5, cutoff=L(1000, 3500), lfoPitch=(.2, .4), lfoRate=(.5, 1.8), fltEnv=(0, .15)))

# ------------------------------------------------------------------------------------------- STRINGS & CHOR
rec('Strings', 'Streicher', 'Cinematic|Hip-Hop|Trap|Pop', 11, 60, 1.6, 'ensemble', **pad(ampA=L(.08, .4), ampR=(.4, 1), oscAWave=(.45, .55), oscBWave=(.45, .55), oscBOct=[0, 1], oscMix=(.3, .5), uniVoices=[3, 5], uniDetune=(.4, .6), uniWidth=.9, fltMode=LP12, cutoff=L(1600, 4500), fltEnv=(.02, .15), modA=.3, lfoPitch=(.1, .22), lfoRate=(4.8, 5.8), lfoDelay=.4, chorusMix=(.1, .4)))
rec('Strings', 'Staccato', 'Drill|Trap|Cinematic|Hip-Hop', 9, 62, .15, 'kurz gestrichen', **pad(ampA=(.008, .025), ampD=(.2, .4), ampS=0, ampR=(.12, .3), modA=.005, modD=.15, modS=0, oscAWave=(.42, .56), oscBWave=SAW, oscBOct=[0, 1], oscMix=(.25, .5), uniVoices=[3, 5], uniDetune=(.35, .55), cutoff=L(1200, 3500), fltEnv=(.1, .3), oscANoise=(.01, .05), chorusMix=.1, reverbMix=(.15, .35)))
rec('Strings', 'Solovioline', 'Cinematic|Afro & Dancehall|Trap', 6, 74, 1.2, 'solo ausdrucksstark', **pad(voiceMode=LEGATO, glide=.06, ampA=(.05, .15), ampR=.25, oscAWave=(.47, .56), oscMix=0, oscANoise=(.01, .03), cutoff=L(2200, 5000), reso=(.1, .3), fltEnv=(.02, .12), modA=.15, lfoPitch=(.3, .45), lfoRate=(5.2, 6.2), lfoDelay=.35, chorusMix=0, uniVoices=1))
rec('Stimmen & Chor', 'Chor', 'Trap|Cinematic|Drill|Ambient', 11, 60, 1.6, 'stimmen', **pad(ampA=L(.08, .5), ampR=(.5, 1.4), oscAType=1, oscATable=FORMANT, oscAWave=(0, 1), waveEnv=(-.25, .25), oscBType=1, oscBTable=FORMANT, oscBWave=(0, 1), oscMix=(.3, .5), uniVoices=[3, 5], uniDetune=(.4, .6), oscANoise=(.01, .06), cutoff=L(1500, 4500), fltEnv=0, lfoPitch=(.1, .25), lfoRate=(4.5, 5.5), lfoDelay=.4))
rec('Stimmen & Chor', 'Geisterstimme', 'Ambient|Cinematic|Lo-Fi', 6, 69, 2, 'hauchig fern', **pad(oscAType=1, oscATable=FORMANT, oscAWave=(.2, 1), oscANoise=(.08, .25), oscMix=0, fltMode=BP, cutoff=L(900, 2200), reso=(.2, .45), fltEnv=0, lfoPitch=(.15, .35), lfoRate=(3.5, 5), reverbMix=(.4, .6)))
rec('Strings', 'Bandstreicher', 'Lo-Fi|Hip-Hop|Synthwave', 7, 60, 1.4, 'band alt', **pad(ampA=(.03, .12), ampR=(.15, .4), oscAWave=(.3, .5), oscBWave=(.4, .6), oscMix=(.3, .5), cutoff=L(700, 1900), fltEnv=(0, .1), oscANoise=(.01, .04), drift=(.6, 1), lfoPitch=(.15, .3), lfoRate=(.7, 2), chorusMix=(.05, .3), reverbMix=(.1, .25)))

# ------------------------------------------------------------------------------------------- BRASS & STAB
def stab(d, **k):
    out = dict(ampA=.003, ampD=d, ampS=0, ampR=('mul', 'ampD', .8), oscBFine=(3, 9), modA=.002, modD=(.1, .35), modS=0, fltKey=.4, velSens=.5, fltMode=LP12, reverbMix=(.1, .28), delayMix=(0, .2), delayDiv=[D8D, D4])
    out.update(k); return out
rec('Brass & Stab', 'Synthbrass', 'Synthwave|Hip-Hop|Pop|Trap', 10, 60, .6, 'blech analog', **stab(1, ampA=(.015, .05), ampS=.75, ampR=(.15, .35), oscAWave=SAW, oscBWave=(.45, .6), oscBSemi=0, oscMix=(.35, .5), uniVoices=[1, 3], uniDetune=(.3, .5), cutoff=L(500, 1500), reso=(.05, .25), fltEnv=(.2, .42), modA=(.03, .1), modD=(.3, .8), modS=.45, chorusMix=(0, .4)))
rec('Brass & Stab', 'Brass-Stab', 'Trap|Hip-Hop|EDM|Boom Bap', 8, 57, .2, 'kurz mächtig', **stab((.25, .6), oscAWave=SAW, oscBWave=SAW, oscBSemi=[0, 7], oscBOct=[-1, 0], oscMix=(.35, .5), uniVoices=[3, 5], uniDetune=(.4, .6), cutoff=L(600, 2000), fltEnv=(.25, .45), modA=.015, fltDrive=(.1, .5)))
rec('Brass & Stab', 'Ravestab', 'Techno|Drum and Bass|Hardstyle|UK Garage', 10, 57, .15, 'rave akkord', **stab((.25, .6), oscAWave=(.5, .75), oscBWave=(.5, .75), oscBSemi=[3, 5, 7, 10], oscMix=.5, uniVoices=[3, 5], uniDetune=(.4, .65), cutoff=L(900, 3500), reso=(.1, .4), fltEnv=(.2, .45), fltDrive=(.2, .7)))
rec('Brass & Stab', 'Dubstab', 'Techno|House|Ambient', 9, 57, .15, 'echo tief', **stab((.25, .6), oscAWave=(.45, .6), oscBWave=(.45, .6), oscBSemi=[3, 7, 10], oscMix=.5, fltMode=[LP24, BP], cutoff=L(350, 1100), reso=(.2, .5), fltEnv=(.15, .35), delayMix=(.3, .5), delayFb=(.5, .7), delayDiv=[D8D, D4D], reverbMix=(.25, .45), reverbSize=.8))
rec('Brass & Stab', 'Quintstab', 'Future Bass|EDM|Trance', 7, 60, .25, 'breit', **stab((.35, .8), oscAWave=SAW, oscBWave=SAW, oscBSemi=7, oscMix=(.35, .5), uniVoices=7, uniDetune=(.55, .8), uniWidth=1, cutoff=L(1800, 6000), fltEnv=(.1, .3)))
rec('Brass & Stab', 'Orchesterhit', 'Hip-Hop|Synthwave|Hardstyle', 6, 53, .3, 'sampler 80er', **stab((.4, .9), oscAWave=(.45, .6), oscBWave=(.5, .8), oscBSemi=[0, 7], oscBOct=1, oscMix=.4, uniVoices=7, uniDetune=(.6, .85), oscANoise=(.1, .25), subLevel=(.1, .3), dropAmt=(1, 5), dropTime=.03, cutoff=L(1500, 4500), fltEnv=(.1, .3), fltDrive=(.2, .6), reverbMix=(.15, .35)))

# ------------------------------------------------------------------------------------------- RHYTHMISCH
rec('Rhythmisch', 'Gater', 'Trance|EDM|Techno', 10, 57, 2, 'zerhackt tempo', **pad(ampA=.005, ampR=.3, oscAWave=SAW, oscBWave=(.5, .7), oscBSemi=[0, 7], oscMix=(.3, .5), uniVoices=[5, 7], uniDetune=(.4, .7), cutoff=L(1500, 5500), fltEnv=0, lfoSync=1, lfoWave=3, lfoDiv=[D8, D8T, D16], lfoAmp=1, delayMix=(.1, .25), reverbMix=(.1, .25)))
rec('Rhythmisch', 'Pumpflächen', 'House|EDM|Future Bass', 8, 60, 2, 'sidechain', **pad(ampA=.01, ampR=.4, oscAWave=(.45, .6), oscBWave=SAW, oscMix=.4, uniVoices=[5, 7], uniDetune=(.45, .7), cutoff=L(1200, 4500), fltEnv=0, lfoSync=1, lfoWave=2, lfoDiv=[D4, D8], lfoAmp=(.8, 1), lfoFilter=(-0, .2)))
rec('Rhythmisch', 'Filterpuls', 'Techno|House|Synthwave', 10, 45, 2, 'pulsierend', **pad(ampA=.005, ampR=.25, oscAWave=(.45, .8), oscBWave=(.45, .8), oscMix=(.3, .5), fltMode=LP24, cutoff=L(350, 1100), reso=(.3, .7), fltEnv=0, lfoSync=1, lfoWave=[2, 3, 0], lfoDiv=[D8, D8D, D16, D16D], lfoFilter=(.45, .85), delayMix=(.1, .3), reverbMix=(.05, .2), chorusMix=0))
rec('Rhythmisch', 'Zufallsfilter', 'Techno|Ambient|Dubstep', 9, 50, 2, 'sample hold', **pad(ampA=.005, ampR=.3, oscAType=1, oscATable=[SPEKTRAL, PWM, DIGITAL, SYNC], oscAWave=(.2, .8), oscMix=(0, .3), oscBWave=SAW, cutoff=L(700, 2200), reso=(.35, .7), fltEnv=0, lfoSync=1, lfoWave=4, lfoDiv=[D8, D16, D16T], lfoFilter=(.5, .9), delayMix=(.1, .35), chorusMix=(0, .3)))
rec('Rhythmisch', 'Tremolotaste', 'Trap|Lo-Fi|R&B', 7, 60, 1.6, 'flatternd', **keys(oscAWave=(0, .35), oscBWave=0, oscBOct=[0, 1], oscMix=(.1, .4), fmAmount=(0, .15), ampS=.6, ampD=2, cutoff=L(900, 3500), lfoSync=1, lfoWave=[0, 1, 3], lfoDiv=[D8, D8T, D16], lfoAmp=(.7, 1), reverbMix=(.15, .35)))

# ------------------------------------------------------------------------------------------- FX
def fx(**k):
    out = dict(ampA=.002, ampD=.8, ampS=0, ampR=.6, modA=.001, modS=0, oscBSemi=0, fltKey=.2, fltMode=LP12, reverbMix=(.1, .3), delayMix=(0, .25), delayDiv=[D8, D16, D8D], velSens=.3)
    out.update(k); return out
rec('FX', 'Laser', 'EDM|Dubstep|Synthwave|Drum and Bass', 9, 72, .3, 'schuss scifi', **fx(oscAWave=(.0, .8), oscMix=0, dropAmt=(24, 36), dropTime=L(.05, .3), ampD=(.2, .7), cutoff=L(4000, 14000), reso=(.1, .5), fmAmount=(0, .3), oscBOct=1))
rec('FX', 'Sirene', 'Afro & Dancehall|Hip-Hop|Drum and Bass|Techno', 8, 69, 1.8, 'alarm dub', **fx(oscAWave=(.2, .8), oscMix=0, ampS=1, ampR=.4, lfoPitch=1, lfoWave=[0, 1, 2, 3], lfoRate=L(.6, 7), cutoff=L(2500, 8000), delayMix=(.2, .45), delayFb=(.4, .65), pitchEnv=(0, .4), modA=.4, modD=1.5))
rec('FX', 'Subdrop', 'Dubstep|Trap|Hardstyle|Cinematic', 7, 36, 1.5, 'bassfall', **fx(oscAWave=(0, .12), oscMix=0, dropAmt=(14, 30), dropTime=(.25, .5), ampD=(1.8, 3.5), ampR=2, cutoff=L(900, 4000), fltDrive=(.1, .6), reverbMix=(0, .12), delayMix=0))
rec('FX', 'Zufallsbot', 'Techno|EDM|Synthwave', 8, 72, 1, 'roboter computer', **fx(oscAWave=(0, .9), oscBWave=0, oscBOct=[0, 1], oscMix=0, fmAmount=(0, .4), lfoWave=4, lfoPitch=1, lfoRate=(8, 24), lfoFilter=(.2, .7), ampS=.9, ampR=.15, cutoff=L(1500, 6000), reso=(.2, .6)))
rec('FX', 'Glitchwelle', 'Dubstep|Future Bass|Techno', 9, 55, .6, 'digital kaputt', **fx(oscAType=1, oscATable=[DIGITAL, SPEKTRAL, SYNC], oscAWave=(0, 1), waveEnv=(-1, 1), oscAWarpMode=[1, 2, 3, 4, 5], oscAWarp=(.3, 1), oscBWave=(0, .6), oscBOct=[1, 2], oscBSemi=[1, 6, 11], oscMix=(0, .3), fmAmount=(.3, .9), fmEnv=(-.5, .5), pitchEnv=(-.6, .6), modD=(.1, .6), ampD=(.3, 1), fltMode=[LP12, BP, HP], cutoff=L(600, 5000), reso=(.2, .7), lfoWave=4, lfoRate=(8, 28), lfoFilter=(0, .6)))
rec('FX', 'Münze', 'Pop|Hip-Hop|EDM', 6, 83, .2, 'game retro', **fx(oscAWave=(.72, .9), oscMix=(0, .4), oscBWave=.75, oscBSemi=[5, 7], oscBOct=1, mixEnv=(.3, .7), modD=(.05, .12), ampD=(.2, .6), cutoff=14000, reverbMix=(0, .15), delayMix=(0, .15)))
rec('FX', 'Bandstopp', 'Lo-Fi|Hip-Hop|House', 6, 57, .7, 'abbremsend', **fx(oscAWave=(.4, .7), oscBWave=(.3, .6), oscBSemi=[3, 7], oscMix=.4, pitchEnv=(-.95, -.65), modA=(.5, 1.0), modD=.5, modS=1, ampA=.002, ampD=(.7, 1.1), cutoff=L(1200, 4000), reverbMix=(0, .1), delayMix=0))
rec('FX', 'Funkspruch', 'Techno|Cinematic|Drum and Bass', 6, 60, 1.2, 'radio störung', **fx(oscANoise=(.4, .8), oscAWave=SQR, oscBWave=SQR, oscBSemi=6, oscMix=.2, fmAmount=(.3, .8), fltMode=BP, cutoff=L(1200, 3000), reso=(.4, .8), lfoWave=4, lfoRate=(9, 26), lfoFilter=(.4, .9), lfoAmp=(.5, 1), ampS=.9, ampR=.1, fltDrive=(.3, .9), reverbMix=(0, .15)))
rec('FX', 'Zauber', 'Pop|Cinematic|Ambient', 6, 84, .4, 'funkelnd', **fx(oscAWave=0, oscBWave=0, oscBOct=2, oscBSemi=[5, 7, 9], oscMix=.3, fmAmount=(.1, .4), lfoWave=4, lfoPitch=(.8, 1), lfoRate=(12, 26), ampD=(.9, 2), ampR=1.5, cutoff=12000, delayMix=(.25, .45), reverbMix=(.3, .5), fxWidth=.7))

# ------------------------------------------------------------------------------------------- RISER & IMPACT
def riser(t, **k):
    out = dict(ampA=t, ampD=.3, ampS=1, ampR=(.1, .5), modA=t, modD=.3, modS=1, modR=.3, oscBSemi=0, fltKey=.1, velSens=.1, reverbMix=(.15, .35), reverbSize=.8, fxWidth=(.3, .8))
    out.update(k); return out
rec('Riser & Impact', 'Rauschriser', 'EDM|House|Trance|Techno', 9, 60, 3.6, 'aufbau rauschen', **riser((2.5, 4), oscANoise=1, oscMix=0, fltMode=[BP, HP, LP24], cutoff=L(250, 700), reso=(.2, .65), fltEnv=(.45, .75)))
rec('Riser & Impact', 'Tonriser', 'EDM|Dubstep|Hardstyle|Future Bass', 9, 55, 3.6, 'aufbau tonal', **riser((2.5, 4), oscAWave=(.45, .8), oscBWave=SAW, oscMix=(.2, .5), uniVoices=[3, 5, 7], uniDetune=(.5, .8), pitchEnv=(.5, .75), fltMode=LP12, cutoff=L(500, 1500), fltEnv=(.3, .6), oscBNoise=(0, .4)))
rec('Riser & Impact', 'Stotterriser', 'Trap|Drum and Bass|Techno|EDM', 7, 57, 3.2, 'aufbau zerhackt', **riser((2, 3.2), oscAWave=(.4, .8), oscANoise=(.1, .5), oscMix=.2, oscBWave=SAW, pitchEnv=(.2, .6), fltMode=[LP12, BP], cutoff=L(500, 1500), fltEnv=(.3, .6), lfoSync=1, lfoWave=[2, 3], lfoDiv=[D16, D16T, D8T, D32], lfoAmp=(.8, 1)))
rec('Riser & Impact', 'Downlifter', 'EDM|Trance|House|Drum and Bass', 9, 60, 2.5, 'abfallend', **fx(oscANoise=(.5, 1), oscAWave=SAW, oscMix=0, pitchEnv=(.2, .6), ampD=(2.2, 4), ampR=3, modD=(1.8, 3.5), fltMode=[BP, LP24], cutoff=L(150, 500), reso=(.1, .5), fltEnv=(.55, .85), reverbMix=(.25, .45), reverbSize=.85, fxWidth=.7, delayMix=0))
rec('Riser & Impact', 'Impact', 'Cinematic|EDM|Dubstep|Trap', 11, 33, .6, 'einschlag', **fx(oscAWave=(0, .3), oscBNoise=1, oscMix=(.05, .2), mixEnv=(.2, .6), modD=(.08, .4), dropAmt=(8, 24), dropTime=(.04, .16), ampD=(1.4, 3.2), ampR=3, cutoff=L(700, 3500), fltEnv=(.05, .3), fltDrive=(.4, .95), reverbMix=(.35, .6), reverbSize=(.8, .97), delayMix=0, fxWidth=(.2, .6)))
rec('Riser & Impact', 'Wusch', 'Cinematic|Pop|Hip-Hop|Trap', 8, 60, .5, 'vorbeizug', **fx(oscANoise=1, oscMix=0, ampA=(.15, .5), ampD=(.3, .8), ampR=.6, modA=(.15, .5), modD=(.3, .8), fltMode=BP, cutoff=L(250, 700), reso=(.15, .5), fltEnv=(.35, .6), fxWidth=(.4, 1), delayMix=0))
rec('Riser & Impact', 'Braam', 'Cinematic|Dubstep', 7, 33, 1.5, 'trailer horn', **fx(oscAWave=(.5, .7), oscBWave=SAW, oscBOct=[-1, 1], oscBFine=(8, 20), oscMix=.45, uniVoices=[5, 7], uniDetune=(.5, .75), ampA=(.01, .06), ampD=(2.5, 4), ampR=2, modA=.08, modD=(1, 2), cutoff=L(300, 900), fltEnv=(.3, .5), fltDrive=(.6, 1), reverbMix=(.3, .5), reverbSize=.92, delayMix=0))

# ------------------------------------------------------------------------------------------- ATMOSPHÄRE
def atmo(**k):
    out = pad(ampA=(1, 3), ampR=(2.5, 5), modA=(2, 4), modD=6, reverbMix=(.4, .6), reverbSize=(.85, .98), velSens=.2)
    out.update(k); return out
rec('Atmosphäre', 'Drone', 'Cinematic|Ambient|Techno', 10, 38, 4, 'dunkel bewegt', **atmo(oscAWave=(.35, .7), oscBWave=(.35, .8), oscBOct=[-1, 0], oscBSemi=[0, 0, 7], oscBFine=(3, 12), oscMix=.5, uniVoices=[1, 3], uniDetune=.4, cutoff=L(250, 900), reso=(.1, .5), fltEnv=(.05, .25), lfoRate=L(.05, .2), lfoFilter=(.1, .3), waveEnv=(0, .3)))
rec('Atmosphäre', 'Unruhe', 'Cinematic|Drill|Techno', 8, 45, 4, 'spannung', **atmo(oscAWave=(.3, .8), oscBWave=(0, .6), oscBSemi=[1, 6, 11], oscBFine=(-20, 20), oscMix=(.3, .5), fmAmount=(.05, .35), cutoff=L(500, 1800), reso=(.1, .5), fltEnv=(0, .2), lfoWave=[0, 1, 4], lfoRate=L(.1, 5), lfoFilter=(.05, .3), lfoPitch=(0, .3)))
rec('Atmosphäre', 'Schimmer', 'Ambient|Future Bass|Pop', 8, 76, 3.5, 'hell schwebend', **atmo(oscAWave=(0, .15), oscBWave=0, oscBOct=1, oscBSemi=[0, 7], oscBFine=(4, 12), oscMix=(.3, .5), fmAmount=(.05, .25), fmEnv=(0, .2), cutoff=L(4000, 11000), fltEnv=0, lfoAmp=(.2, .6), lfoRate=(1.5, 6), delayMix=(.2, .4), fxWidth=.7))
rec('Atmosphäre', 'Vinylnebel', 'Lo-Fi|Boom Bap|Hip-Hop', 6, 57, 3, 'staub band', **atmo(ampA=(.3, 1), oscAWave=(.2, .5), oscBWave=(.2, .5), oscBSemi=[3, 7], oscMix=.45, oscANoise=(.08, .2), cutoff=L(400, 1200), fltEnv=0, drift=1, lfoPitch=(.2, .35), lfoRate=(.4, 1.2), reverbMix=(.25, .4)))
rec('Atmosphäre', 'Tiefsee', 'Ambient|Drum and Bass|Dubstep', 7, 43, 4, 'unterwasser', **atmo(oscAType=1, oscATable=[SPEKTRAL, FORMANT, OBERTON], oscAWave=(0, .5), waveEnv=(.3, .8), oscBWave=0, oscMix=(.2, .5), fltMode=LP24, cutoff=L(280, 850), reso=(.2, .6), fltEnv=(.05, .25), lfoRate=L(.06, .4), lfoFilter=(.15, .35), delayMix=(.1, .3)))

# =============================================================================================== second round:
# instruments, voices, tape keys, bowed and electronic textures, so that every classic category is well filled

# ------------------------------------------------------------------------------------------- GITARRE
# a plucked string: bright saw/pulse whose filter closes quickly, a tiny noise for the plectrum
def string(d, **k):
    out = dict(ampA=.001, ampD=d, ampS=0, ampR=(.12, .3), oscBSemi=0, oscBFine=(1, 5), modA=.001, modD=(.12, .4), modS=0, modR=.2, fltMode=LP12, fltKey=.6, velSens=.7, drift=.15,
               reverbMix=(.06, .2), delayMix=0)
    out.update(k); return out
rec('Gitarre', 'Nylongitarre', 'R&B|Lo-Fi|Trap|Afro & Dancehall', 9, 60, .6, 'gezupft weich', **string((1.2, 2.4), oscAWave=(.28, .42), oscBWave=(.1, .3), oscMix=(.2, .45), cutoff=L(420, 1000), fltEnv=(.25, .42), fmAmount=(0, .04)))
rec('Gitarre', 'Stahlsaite', 'Pop|Hip-Hop|Cinematic|Trap', 9, 60, .7, 'gezupft hell', **string((1.6, 3.4), oscAWave=(.48, .62), oscBWave=(.8, .93), oscMix=(.2, .45), cutoff=L(700, 1700), fltEnv=(.3, .48), reso=(.05, .25)))
rec('Gitarre', 'Dämpfgitarre', 'R&B|Pop|House|Hip-Hop', 8, 55, .12, 'abgedämpft funk', **string((.14, .34), ampR=.08, oscAWave=(.5, .7), oscBWave=(.75, .9), oscMix=(.15, .4), cutoff=L(420, 1100), fltEnv=(.25, .45), modD=(.04, .12), fltDrive=(.1, .45), chorusMix=(0, .3)))
rec('Gitarre', 'Chorusgitarre', 'Synthwave|Trap|Pop|Lo-Fi', 9, 62, .7, 'clean breit', **string((1.4, 3), oscAWave=(.55, .7), oscBWave=(.85, .95), oscMix=(.25, .5), cutoff=L(700, 1800), fltEnv=(.22, .4), chorusMix=(.4, .75), delayMix=(.1, .28), delayDiv=[D8, D8D, D4], reverbMix=(.18, .35)))
rec('Gitarre', 'Zerrgitarre', 'Hardstyle|Dubstep|Cinematic|Trap', 9, 45, .9, 'verzerrt powerchord', **string((3, 6), ampS=(.3, .6), ampR=.12, oscAWave=(.55, .72), oscBWave=(.55, .72), oscBSemi=7, oscBFine=(1, 4), oscMix=(.3, .5), cutoff=L(1400, 3200), fltEnv=(.05, .2), fltDrive=(.85, 1), reverbMix=(.04, .15), fxWidth=(0, .4)))
rec('Gitarre', 'Flageolett', 'Ambient|Lo-Fi|Cinematic|Trap', 7, 76, .5, 'oberton zart', **string((1.4, 3), oscAWave=(0, .12), oscBWave=0, oscBOct=1, oscMix=(.1, .3), cutoff=L(2500, 7000), fltEnv=(0, .15), oscANoise=(0, .01), reverbMix=(.25, .45), delayMix=(.1, .3)))
rec('Gitarre', 'Harfe', 'Cinematic|Trap|Pop|Ambient', 8, 67, .5, 'zupfinstrument edel', **string((1.4, 3), ampR=(.6, 1.4), oscAWave=(.15, .32), oscBWave=(0, .2), oscBOct=[0, 1], oscMix=(.15, .35), cutoff=L(900, 2600), fltEnv=(.15, .35), reverbMix=(.2, .4)))

# ------------------------------------------------------------------------------------------- WORLD INSTRUMENTS (sorted by what they are)
rec('Gitarre', 'Bordunlaute', 'Hip-Hop|Trap|Ambient|Drum and Bass', 8, 57, .8, 'orientalisch schnarrend', **string((1.6, 3.4), oscAWave=(.8, .93), oscBWave=(.85, .95), oscBOct=[0, 1], oscBFine=(4, 14), oscMix=(.3, .5), cutoff=L(900, 2200), reso=(.3, .6), fltEnv=(.2, .45), modD=(.4, 1.2), dropAmt=(.3, 1.2), dropTime=(.05, .12)))
rec('Gitarre', 'Wölbzither', 'Trap|Drill|Lo-Fi|Cinematic', 8, 67, .35, 'fernost gezupft', **string((.7, 1.5), oscAWave=(.35, .5), oscBWave=(.7, .85), oscMix=(.2, .4), cutoff=L(1000, 2600), fltEnv=(.25, .45), modD=(.06, .18), dropAmt=(.4, 1.5), dropTime=(.02, .06), reverbMix=(.12, .3)))
rec('Gitarre', 'Hackbrett', 'Cinematic|Trap|Afro & Dancehall|Trance', 7, 69, .3, 'gehämmert schwebend', **string((.8, 1.8), oscAWave=(.45, .6), oscBWave=(.45, .6), oscBFine=(8, 16), oscMix=.5, cutoff=L(1600, 4000), fltEnv=(.2, .4), modD=(.05, .15), reverbMix=(.15, .35)))
rec('Glocken', 'Handpan', 'Ambient|Afro & Dancehall|Lo-Fi|House', 8, 62, .4, 'meditativ rund', **bell((.9, 2.2), oscBOct=1, oscBSemi=[0, 7], oscBFine=(-6, 6), oscMix=(.12, .32), fmAmount=(.02, .1), fmEnv=(.05, .15), modD=(.03, .1), cutoff=L(1800, 5000), reverbMix=(.2, .4)))
rec('Glocken', 'Gamelan', 'Ambient|Cinematic|Techno|Trap', 7, 65, .5, 'bronze schwebend', **bell((1.2, 3), oscBOct=1, oscBSemi=[4, 6, 9], oscBFine=(-45, 45), oscMix=(.2, .42), fmAmount=(.1, .3), lfoAmp=(.1, .35), lfoRate=(4.5, 7), cutoff=L(2500, 8000)))
rec('Lead', 'Bambusflöte', 'Trap|Ambient|Afro & Dancehall|Cinematic', 8, 72, .8, 'hauchig fernost', **lead(oscAWave=(0, .16), oscANoise=(.06, .16), oscMix=0, ampA=(.03, .09), fltMode=LP12, cutoff=L(1500, 4000), reso=(.1, .3), fltEnv=(.05, .2), modD=.15, dropAmt=(0, .6), dropTime=.06, lfoPitch=(.15, .35), lfoAmp=(.05, .25), reverbMix=(.2, .38)))
rec('Lead', 'Rohrblatt', 'Cinematic|Ambient|Hip-Hop|Afro & Dancehall', 8, 64, 1, 'klagend holz', **lead(oscAWave=(.68, .78), oscMix=0, oscANoise=(.01, .05), ampA=(.04, .1), fltMode=LP12, cutoff=L(800, 2000), reso=(.2, .45), fltEnv=(.05, .2), modA=.08, modD=.4, lfoPitch=(.2, .4), glide=(.05, .12), reverbMix=(.18, .35)))

# ------------------------------------------------------------------------------------------- BRASS / WOODWIND / ACCORDION
rec('Brass & Stab', 'Trompete', 'Hip-Hop|Afro & Dancehall|Boom Bap|Pop', 8, 67, .6, 'solo blech', **lead(oscAWave=(.48, .58), oscMix=0, ampA=(.02, .05), ampS=.8, ampR=.12, fltMode=LP12, cutoff=L(900, 1900), reso=(.1, .3), fltEnv=(.15, .32), modA=(.03, .07), modD=.4, modS=.6, lfoPitch=(.1, .28), delayMix=(0, .12)))
rec('Brass & Stab', 'Hornsatz', 'Cinematic|Hip-Hop|Trap', 8, 48, 1.2, 'orchester breit', **stab(1, ampA=(.05, .16), ampS=.85, ampR=(.3, .6), oscAWave=(.42, .52), oscBWave=(.42, .52), oscBSemi=0, oscBOct=[-1, 0], oscMix=(.35, .5), uniVoices=[3, 5], uniDetune=(.35, .5), cutoff=L(450, 1100), fltEnv=(.12, .3), modA=(.08, .2), modD=1, modS=.6, reverbMix=(.22, .4), reverbSize=.8))
rec('Keys', 'Akkordeon', 'Pop|Afro & Dancehall|Lo-Fi|House', 7, 64, .7, 'balg musette', **keys(oscAWave=(.62, .74), oscBWave=(.55, .7), oscBFine=(9, 18), oscBOct=[0, 1], oscMix=(.35, .5), ampA=(.02, .05), ampS=1, ampR=.09, cutoff=L(1800, 4500), fltEnv=0, velSens=.3))
rec('Keys', 'Flügel', 'Pop|Hip-Hop|Cinematic|R&B', 8, 60, .8, 'klavier hämmer', **keys(oscAWave=(.3, .42), oscBWave=(.1, .28), oscBOct=[0, 1], oscBFine=(1, 3), oscMix=(.2, .4), ampD=(2, 4.5), ampS=0, ampR=(.2, .4), cutoff=L(700, 1700), fltEnv=(.2, .4), modD=(.25, .9), fltKey=.5, drift=.05, reverbMix=(.12, .28), reverbSize=.7))
rec('Keys', 'Celesta', 'Cinematic|Lo-Fi|Pop|Trap', 7, 76, .4, 'märchenhaft', **keys(oscAWave=0, oscBWave=0, oscBOct=2, oscMix=(.05, .2), fmAmount=(0, .06), fmEnv=(.03, .12), modD=(.04, .12), ampD=(.8, 1.8), ampS=0, cutoff=L(3500, 9000), fltEnv=0, reverbMix=(.2, .38)))
rec('Keys', 'Polysynth', 'Synthwave|Pop|R&B|House', 10, 60, .7, 'analog akkorde', **keys(oscAWave=(.45, .75), oscBWave=(.45, .75), oscBFine=(5, 12), oscBOct=[-1, 0], oscMix=(.35, .5), ampA=(.003, .03), ampS=(.45, .8), ampR=(.2, .6), fltMode=LP24, cutoff=L(600, 1900), reso=(.05, .35), fltEnv=(.15, .4), modD=(.3, 1), modS=.2, chorusMix=(.1, .5)))
rec('Keys', 'Digitaltaste', 'Pop|Future Bass|Trance|Synthwave', 9, 64, .7, 'glas fm bühne', **keys(oscAWave=SINE, oscBWave=(0, .2), oscBOct=[1, 2], oscBSemi=[0, 7], oscMix=(.03, .15), fmAmount=(.08, .2), fmEnv=(.1, .3), modD=(.1, .5), ampS=(.2, .5), ampR=(.3, .8), cutoff=L(3500, 12000), fltEnv=0, chorusMix=(.25, .55), reverbMix=(.15, .3)))

# ------------------------------------------------------------------------------------------- ORGEL
def organ(**k):
    return keys(ampS=1, ampD=1, ampR=(.05, .15), fltEnv=0, velSens=.15, oscBSemi=0, **k)
rec('Orgel', 'Kirchenorgel', 'Cinematic|Trap|Trance|Ambient', 9, 55, 1.4, 'pfeifen sakral', **{**organ(oscAType=1, oscATable=OBERTON, oscAWave=(.25, .7), oscBWave=(0, .25), oscBOct=[-1, 1, 2], oscMix=(.3, .5), subLevel=(.1, .4), cutoff=L(2500, 8000), drift=.05), 'ampA': (.02, .06), 'ampR': (.3, .8), 'reverbMix': (.35, .55), 'reverbSize': (.85, .97)})
rec('Orgel', 'Rockorgel', 'Hip-Hop|Boom Bap|House|Pop', 8, 60, .7, 'verzerrt rotierend', **{**organ(oscAType=1, oscATable=OBERTON, oscAWave=(.2, .6), oscBWave=0, oscBOct=[1, 2], oscMix=(.2, .4), subLevel=(.1, .3), fltDrive=(.45, .85), cutoff=L(1800, 5000)), 'lfoPitch': (.12, .3), 'lfoAmp': (.15, .4), 'lfoRate': (5.8, 7), 'chorusMix': (.2, .5)})
rec('Orgel', 'Heimorgel', 'Lo-Fi|Boom Bap|Synthwave|R&B', 8, 60, .7, 'transistor nostalgisch', **{**organ(oscAWave=(.68, .8), oscBWave=(.6, .76), oscBOct=[0, 1], oscMix=(.3, .5), cutoff=L(1100, 3200)), 'oscBFine': (2, 9), 'lfoPitch': (.12, .35), 'lfoRate': (5, 6.6), 'drift': (.3, .7), 'reverbMix': (.12, .3)})
rec('Orgel', 'Harmonium', 'Ambient|Cinematic|Lo-Fi', 7, 57, 1.4, 'balg schwebend', **{**organ(oscAWave=(.6, .75), oscBWave=(.5, .7), oscBOct=[0, -1], oscMix=(.35, .5), cutoff=L(800, 2000), oscANoise=(0, .015)), 'oscBFine': (5, 12), 'ampA': (.08, .2), 'ampR': (.2, .5), 'reverbMix': (.2, .4)})

# ------------------------------------------------------------------------------------------- STIMMEN & CHOR
def voice(**k):
    out = pad(oscAType=1, oscATable=FORMANT, oscBType=1, oscBTable=FORMANT, uniVoices=[3, 5], uniDetune=(.35, .55), fltEnv=0, lfoRate=(4.6, 5.6), lfoDelay=.4, lfoPitch=(.1, .25))
    out.update(k); return out
rec('Stimmen & Chor', 'Frauenchor', 'Cinematic|Trance|Trap|Ambient', 9, 69, 1.6, 'hell aaah', **voice(ampA=L(.08, .4), ampR=(.5, 1.2), oscAWave=(.0, .45), oscBWave=(.1, .6), oscBOct=0, oscMix=(.35, .5), waveEnv=(-.1, .15), oscANoise=(.01, .05), cutoff=L(2200, 5000), reverbMix=(.25, .45)))
rec('Stimmen & Chor', 'Männerchor', 'Cinematic|Drill|Hip-Hop|Techno', 9, 48, 1.8, 'tief sakral', **voice(ampA=L(.1, .45), ampR=(.6, 1.4), oscAWave=(.4, .95), oscBWave=(.5, 1), oscBOct=[0, -1], oscMix=(.35, .5), waveEnv=(-.15, .1), oscANoise=(0, .03), cutoff=L(900, 2400), reverbMix=(.3, .5), reverbSize=.88))
rec('Stimmen & Chor', 'Vokalstab', 'House|Future Bass|UK Garage|EDM', 9, 64, .18, 'kurz chop', **voice(ampA=.004, ampD=(.2, .5), ampS=0, ampR=.15, oscAWave=(0, 1), oscBWave=(0, 1), oscBOct=0, oscMix=(.1, .4), waveEnv=(-.7, .7), modA=(.01, .05), modD=(.1, .3), modS=0, uniVoices=[1, 3], dropAmt=(0, 2), dropTime=.03, lfoPitch=0, cutoff=L(2500, 7000), delayMix=(.05, .25), reverbMix=(.1, .28)))
rec('Stimmen & Chor', 'Kehlgesang', 'Ambient|Techno|Cinematic|Dubstep', 7, 41, 2.2, 'oberton bordun', **voice(ampA=(.1, .3), oscAWave=(.2, .9), oscMix=(0, .25), oscBWave=(.3, .9), oscBOct=0, uniVoices=1, fltMode=BP, cutoff=L(600, 1800), reso=(.55, .8), lfoFilter=(.12, .35), lfoRate=L(.15, .9), lfoDelay=0, lfoPitch=0, fltDrive=(.1, .5), reverbMix=(.2, .4)))
rec('Stimmen & Chor', 'Summen', 'Lo-Fi|R&B|Ambient|Trap', 7, 60, 1.4, 'mund zu warm', **voice(ampA=(.08, .25), oscAWave=(.6, 1), oscBWave=(.6, 1), oscBOct=0, oscMix=(.3, .5), cutoff=L(450, 1000), oscANoise=0, uniVoices=[1, 3], chorusMix=(.1, .4), reverbMix=(.18, .38)))

# ------------------------------------------------------------------------------------------- STRINGS: bowed, string machines, tape
rec('Strings', 'Cello', 'Cinematic|Hip-Hop|Trap|R&B', 8, 48, 1.2, 'solo dunkel', **pad(voiceMode=LEGATO, glide=(.03, .08), ampA=(.05, .14), ampR=.25, oscAWave=(.48, .58), oscMix=(0, .2), oscBWave=.5, oscBFine=(2, 5), oscANoise=(.005, .025), cutoff=L(900, 2400), reso=(.15, .4), fltEnv=(.03, .15), modA=.12, lfoPitch=(.18, .34), lfoRate=(4.8, 5.8), lfoDelay=.35, chorusMix=0, uniVoices=1))
rec('Strings', 'Streichglas', 'Ambient|Cinematic|Techno', 8, 74, 2, 'gestrichen eisig', **pad(ampA=(.25, .8), ampR=(.6, 1.5), oscAWave=(0, .14), oscBWave=0, oscBOct=1, oscBSemi=[0, 7, 9], oscBFine=(-14, 14), oscMix=(.15, .4), fmAmount=(.03, .16), oscANoise=(.0, .03), cutoff=L(3000, 9000), fltEnv=0, lfoAmp=(.15, .5), lfoRate=(3, 7), reverbMix=(.3, .5)))
rec('Strings', 'Streichmetall', 'Cinematic|Techno|Ambient|Dubstep', 8, 50, 2.4, 'gestrichen reibend', **pad(ampA=(.3, 1), ampR=(.6, 1.4), oscAWave=(.35, .6), oscBWave=(0, .4), oscBSemi=[1, 6, 8, 11], oscBFine=(-30, 30), oscMix=(.2, .45), fmAmount=(.12, .4), oscANoise=(.02, .08), fltMode=BP, cutoff=L(700, 2400), reso=(.25, .6), fltEnv=(.05, .25), modA=(.5, 1.5), lfoAmp=(.1, .4), lfoRate=(4, 9), reverbMix=(.25, .45)))
rec('Strings', 'Stringmaschine', 'Synthwave|Pop|Hip-Hop|Trance', 10, 60, 1.5, 'ensemble 70er', **pad(ampA=L(.04, .3), ampR=(.4, 1.1), oscAWave=(.46, .56), oscBWave=(.46, .56), oscBOct=1, oscBFine=(2, 7), oscMix=(.3, .55), fltMode=LP12, cutoff=L(2200, 7000), fltEnv=0, uniVoices=[1, 3], uniDetune=(.3, .45), chorusMix=(.6, 1), chorusRate=(.6, 2.4), chorusDepth=(.4, .8)))
rec('Strings', 'Phasenstreicher', 'Synthwave|Techno|Ambient', 7, 57, 1.8, 'wandernd analog', **pad(ampA=L(.08, .4), ampR=(.5, 1.2), oscAWave=(.48, .58), oscBWave=(.48, .58), oscBOct=[0, 1], oscMix=(.4, .5), fltMode=NOTCH, cutoff=L(700, 2200), reso=(.2, .6), fltEnv=0, lfoRate=L(.12, .6), lfoFilter=(.3, .6), chorusMix=(.5, .9), chorusRate=(.3, 1)))
rec('Strings', 'Pizzicato', 'Pop|Trap|Cinematic|Afro & Dancehall', 8, 62, .12, 'gezupft orchester', **string((.18, .42), ampR=.15, oscAWave=(.3, .5), oscBWave=(.3, .5), oscBFine=(6, 14), oscMix=.45, uniVoices=[1, 3], uniDetune=.35, cutoff=L(600, 1500), fltEnv=(.2, .36), modD=(.04, .1), reverbMix=(.15, .35)))
rec('Lead', 'Bandflöte', 'Lo-Fi|Hip-Hop|Synthwave|Ambient', 8, 65, 1, 'tonband alt', **pad(ampA=(.03, .09), ampR=(.12, .3), oscAWave=(.05, .22), oscBWave=0, oscBFine=(3, 8), oscMix=(.2, .4), oscANoise=(.02, .06), cutoff=L(1000, 2400), fltEnv=(0, .1), drift=(.6, 1), lfoPitch=(.15, .32), lfoRate=(.8, 2.6), chorusMix=(0, .2), reverbMix=(.12, .28)))
rec('Stimmen & Chor', 'Bandchor', 'Lo-Fi|Hip-Hop|Cinematic|Trap', 8, 60, 1.4, 'tonband verwaschen', **voice(ampA=(.04, .14), ampR=(.2, .5), oscAWave=(.1, .9), oscBWave=(.1, .9), oscBOct=0, oscMix=.45, oscANoise=(.01, .04), drift=(.6, 1), cutoff=L(900, 2000), lfoPitch=(.14, .3), lfoRate=(.7, 2.2), lfoDelay=0, chorusMix=(0, .2), reverbMix=(.12, .28)))
rec('Orgel', 'Lichttonorgel', 'Lo-Fi|Boom Bap|Synthwave|Pop', 8, 60, .8, 'optisch körnig', **{**organ(oscAWave=(.55, .72), oscBWave=(.2, .5), oscBOct=[0, 1], oscMix=(.3, .5), fltMode=BP, cutoff=L(700, 1600), reso=(.05, .25), oscANoise=(.03, .1), fltDrive=(.15, .45)), 'oscBFine': (4, 10), 'drift': (.6, 1), 'lfoPitch': (.12, .28), 'lfoRate': (.8, 3)})

# ------------------------------------------------------------------------------------------- ELECTRONIC COLOURS
rec('Pad', 'Morphfläche', 'Ambient|Techno|Trance|Cinematic', 9, 55, 3.5, 'lang wandernd', **pad(ampA=(.02, .3), ampD=(4, 8), ampS=(.3, .6), ampR=(1.5, 3), oscAType=1, oscATable=[PWM, SYNC, SPEKTRAL], oscAWave=(0, .5), waveEnv=(.3, .7), modA=.01, modD=(3, 6), modS=.1, oscBWave=SAW, oscMix=(.2, .45), uniVoices=[3, 5], uniDetune=(.35, .55), fltMode=LP24, cutoff=L(500, 1500), reso=(.1, .45), fltEnv=(.25, .5), delayMix=(.05, .2)))
rec('Pluck', 'Kurzsequenz', 'Techno|Synthwave|Trance|House', 9, 57, .08, 'staccato trocken', **pluck((.08, .2), oscAWave=(.45, .8), oscBWave=(.45, .8), oscBOct=[-1, 0, 1], oscMix=(.25, .5), fltMode=LP24, cutoff=L(300, 1000), reso=(.2, .55), fltEnv=(.3, .55), modD=(.04, .1), delayMix=(0, .15), reverbMix=(0, .1)))
rec('Lead', 'Fuzzlead', 'Dubstep|Techno|Hip-Hop|Hardstyle', 8, 60, .7, 'fuzz kaputt', **lead(oscAWave=(.55, .8), oscBWave=SAW, oscBSemi=[0, 7], oscBOct=[-1, 0], oscMix=(.2, .45), fltMode=[LP12, BP], cutoff=L(900, 2800), reso=(.3, .65), fltDrive=(.88, 1), fltEnv=(.05, .25), modD=.4, delayMix=(0, .15)))
rec('Lead', 'Rückkopplung', 'Cinematic|Dubstep|Techno', 7, 69, 1.4, 'feedback schreiend', **lead(oscAWave=(0, .3), oscBWave=0, oscBOct=1, oscBSemi=[0, 7], oscMix=(.2, .5), ampA=(.15, .5), fltMode=BP, cutoff=L(1200, 3000), reso=(.6, .85), fltKey=1, fltDrive=(.8, 1), oscANoise=(.01, .06), lfoPitch=(.15, .4), lfoAmp=(.1, .3), reverbMix=(.2, .4), delayMix=(.1, .3)))
rec('Pad', 'Zerrwand', 'Cinematic|Dubstep|Techno|Hardstyle', 8, 43, 2, 'verzerrt massiv', **pad(ampA=(.02, .3), ampR=(.5, 1.2), oscAWave=(.45, .75), oscBWave=(.5, .8), oscBOct=[-1, 0], oscBSemi=[0, 7], oscMix=(.4, .5), uniVoices=[3, 5], uniDetune=(.45, .65), cutoff=L(700, 2200), reso=(.1, .4), fltDrive=(.85, 1), fltEnv=(0, .15), lfoRate=L(.1, .6), lfoFilter=(.05, .25)))
rec('Rhythmisch', 'Triolenpuls', 'Trap|Drill|Techno|Cinematic', 8, 45, 2, 'triolisch treibend', **pad(ampA=.005, ampR=.25, oscAWave=(.3, .75), oscBWave=(.4, .8), oscBOct=[-1, 0], oscMix=(.3, .5), fltMode=LP24, cutoff=L(400, 1300), reso=(.15, .5), fltEnv=0, lfoSync=1, lfoWave=2, lfoDiv=[D4T, D8T, D16T], lfoAmp=(.7, 1), lfoFilter=(.2, .5), delayMix=(.05, .2), chorusMix=0, reverbMix=(.05, .2)))
rec('Rhythmisch', 'Glaspuls', 'Ambient|Future Bass|House|Pop', 8, 72, 2, 'hell perlend', **pad(ampA=.005, ampR=.5, oscAWave=(0, .15), oscBWave=0, oscBOct=[1, 2], oscBSemi=[0, 7], oscBFine=(-5, 5), oscMix=(.2, .4), fmAmount=(.05, .22), cutoff=L(3500, 10000), fltEnv=0, lfoSync=1, lfoWave=2, lfoDiv=[D8, D8D, D16], lfoAmp=(.85, 1), delayMix=(.2, .4), delayDiv=[D8D, D4D], reverbMix=(.2, .35)))
rec('Rhythmisch', 'Punktierung', 'House|Trance|Synthwave|EDM', 8, 57, 2, 'punktiert schiebend', **pad(ampA=.004, ampR=.3, oscAWave=(.45, .75), oscBWave=(.45, .75), oscMix=(.35, .5), uniVoices=[1, 3, 5], uniDetune=(.35, .55), cutoff=L(700, 2600), reso=(.1, .4), fltEnv=0, lfoSync=1, lfoWave=2, lfoDiv=[D8D, D16D], lfoAmp=(.6, 1), lfoFilter=(.15, .5), delayMix=(.15, .35), delayDiv=[D8, D8D], chorusMix=(0, .3)))
rec('FX', 'Schaltfehler', 'Techno|Dubstep|Drum and Bass|Hip-Hop', 9, 50, .8, 'circuit bend kaputt', **fx(oscAWave=(.5, 1), oscBWave=(.3, .9), oscBOct=[-1, 0, 1], oscBSemi=[1, 5, 6, 11], oscMix=(0, .35), fmAmount=(.35, .95), lfoWave=[3, 4], lfoRate=L(5, 28), lfoPitch=(.3, 1), lfoFilter=(.3, .9), lfoAmp=(0, .7), ampS=.9, ampR=.08, cutoff=L(900, 4000), reso=(.3, .7), fltDrive=(.3, .9), delayMix=(0, .15), reverbMix=(0, .12)))
rec('FX', 'Stinger', 'Cinematic|Trap|Dubstep|Hip-Hop', 8, 60, .4, 'akzent schrill', **fx(oscAWave=(.4, .7), oscBWave=(.4, .8), oscBSemi=[1, 6, 11], oscMix=(.4, .5), uniVoices=[5, 7], uniDetune=(.5, .8), ampD=(.6, 1.6), ampR=1, cutoff=L(2000, 6000), fltEnv=(.05, .3), modD=(.3, .8), fltDrive=(.2, .7), reverbMix=(.3, .5), reverbSize=.88, delayMix=0))
rec('Riser & Impact', 'Rückwärtsschlag', 'Pop|Trap|EDM|Cinematic', 8, 60, 1.2, 'reverse sog', **riser((.7, 1.2), ampR=.02, modR=.02, oscAWave=(.4, .8), oscANoise=(.3, .9), oscBWave=SAW, oscBSemi=[0, 7], oscMix=(.1, .4), fltMode=[LP12, HP], cutoff=L(500, 1600), fltEnv=(.35, .6), reverbMix=(.05, .15)))
rec('Riser & Impact', 'Holzschlag', 'Cinematic|Afro & Dancehall|Hip-Hop|Techno', 7, 40, .3, 'taiko groß', **oneshot((.6, 1.4), oscAWave=(0, .2), oscBNoise=1, oscMix=(0, .04), mixEnv=(.2, .45), modD=L(.01, .04), modS=0, dropAmt=(5, 12), dropTime=(.03, .08), cutoff=L(700, 2600), fltDrive=(.25, .7), reverbMix=(.22, .45), reverbSize=(.75, .95), fxWidth=(0, .3)))
rec('Percussion', 'Tabla', 'Afro & Dancehall|Trap|Drum and Bass|Ambient', 8, 57, .2, 'handtrommel singend', **oneshot((.2, .55), oscAWave=(0, .15), oscBWave=0, oscBOct=1, oscBSemi=[0, 2], oscBFine=(-12, 12), oscMix=(.1, .3), fmAmount=(0, .12), fmEnv=(.05, .25), modD=(.01, .05), modS=0, pitchEnv=(-.12, .1), dropAmt=(0, 4), dropTime=.02, cutoff=L(1600, 5000), fltKey=.6, reverbMix=(.03, .15)))

# ------------------------------------------------------------------------------------------- TEXTURES (electronic, never wind or footsteps)
rec('Atmosphäre', 'Netzbrummen', 'Techno|Cinematic|Lo-Fi|Ambient', 8, 36, 3, 'strom brummend', **atmo(ampA=(.2, 1), oscAWave=(.5, .85), oscBWave=(.5, .9), oscBOct=[1, 2], oscBFine=(-6, 6), oscMix=(.25, .5), fltMode=[BP, LP12], cutoff=L(300, 1400), reso=(.2, .6), fltEnv=0, fltDrive=(.3, .8), lfoWave=[0, 4], lfoRate=L(.2, 9), lfoAmp=(.05, .3), lfoFilter=(.05, .3)))
rec('Atmosphäre', 'Datenstrom', 'Techno|Drum and Bass|Dubstep|Cinematic', 8, 60, 3, 'digital knisternd', **atmo(ampA=(.05, .5), oscAType=1, oscATable=[DIGITAL, SPEKTRAL], oscAWave=(.2, .9), waveEnv=(-.4, .4), oscANoise=(.15, .5), oscBWave=.9, oscBOct=2, oscBSemi=6, oscMix=(0, .25), fmAmount=(.3, .8), fltMode=[BP, HP], cutoff=L(1200, 3500), reso=(.3, .7), fltEnv=0, lfoWave=4, lfoRate=L(6, 26), lfoFilter=(.35, .8), lfoAmp=(.3, .8), delayMix=(.1, .3)))
rec('Atmosphäre', 'Klangteppich', 'Ambient|Lo-Fi|Cinematic|Future Bass', 9, 52, 4, 'weit harmonisch', **atmo(oscAWave=(.25, .5), oscBWave=(.2, .5), oscBSemi=[0, 5, 7], oscBOct=[0, 1], oscBFine=(4, 12), oscMix=(.35, .5), uniVoices=[3, 5], uniDetune=(.35, .55), cutoff=L(500, 1700), fltEnv=(.05, .3), modA=(1.5, 3.5), lfoRate=L(.05, .25), lfoFilter=(.1, .3), chorusMix=(.2, .5), reverbMix=(.35, .55)))
rec('Atmosphäre', 'Obertonnebel', 'Ambient|Cinematic|Trance', 8, 50, 4, 'granular schwebend', **atmo(oscAType=1, oscATable=[OBERTON, FMBELL], oscAWave=(0, .4), waveEnv=(.3, .8), modA=(2, 4), oscBWave=0, oscBOct=2, oscBSemi=[0, 7], oscBFine=(-8, 8), oscMix=(.15, .4), uniVoices=[1, 3], uniDetune=.35, cutoff=L(1200, 4500), fltEnv=0, lfoAmp=(.1, .4), lfoRate=L(.2, 4), delayMix=(.2, .4), reverbMix=(.35, .55)))

# ------------------------------------------------------------------------------------------- METAL (single notes and power chords, never phrases)
# Oscillator type 2 is a plucked string: Form = where it is picked, Warp = palm of the hand on the bridge, noise = pick.
# Unison 2 plays every note twice, left and right, like a doubled guitar. Amplifier and cabinet sit in the effect rack.
WARMAMP, TUBE, CRUNCH, HIGHGAIN, FUZZ = range(5)
NOCAB, MODERN, VINTAGE, COMBO, SMALL, BASSCAB = range(6)
def axe(**k):
    out = dict(oscAType=2, oscBType=2, oscAWave=(.45, .7), oscBWave=('mul', 'oscAWave', .95), oscAWarp=(.02, .1), oscBWarp=('mul', 'oscAWarp', 1.0), oscANoise=(.15, .4), oscMix=0, oscBOct=0, oscBSemi=7, oscBFine=(-2, 2),
               uniVoices=2, uniDetune=(.18, .36), uniWidth=1, drift=(.05, .15), dropAmt=(.1, .35), dropTime=.03, ampA=.001, ampD=14, ampS=.9, ampR=(.05, .09), modS=0, fltMode=LP12, cutoff=18000, reso=0,
               fltEnv=0, fltKey=0, velSens=.35, synthLevel=0, reverbMix=0, drvOn=1, drvType=HIGHGAIN, drvGain=(.45, .75), drvCab=MODERN, drvBass=(-.1, .3), drvMid=(-.35, .15), drvTreble=(-.1, .3), gateOn=1, gateThr=-56, gateRel=(40, 90), fxWidthMode=0)
    out.update(k); return out
rec('Gitarre', 'Metalgitarre', 'Metal', 8, 40, 1.2, 'powerchord verzerrt breit', **axe(oscMix=(.36, .46), drvCab=[MODERN, MODERN, VINTAGE]))
rec('Gitarre', 'Riffgitarre', 'Metal', 7, 45, 1.0, 'einzelton verzerrt breit', **axe(drvGain=(.4, .65), drvMid=(-.1, .3), drvCab=[MODERN, VINTAGE]))
rec('Gitarre', 'Palm Mute', 'Metal', 8, 40, .3, 'abgedämpft tight powerchord', **axe(oscMix=(.3, .44), oscAWarp=(.5, .74), drvBass=(.15, .5), drvGain=(.5, .8), oscANoise=(.3, .6), gateRel=(30, 60)))
rec('Gitarre', 'Djentgitarre', 'Metal', 7, 33, .35, 'tief tight modern', **axe(oscAWave=(.65, .85), oscAWarp=(.4, .64), drvMid=(.1, .4), drvTreble=(.1, .4), drvBass=(-.4, 0), drvGain=(.4, .65), oscANoise=(.4, .8), gateThr=-50, gateRel=(20, 40), compOn=1, compThr=-24, compAtk=(8, 20), compGain=0))
rec('Gitarre', 'Thrashgitarre', 'Metal', 6, 40, .8, 'mittenloch aggressiv', **axe(oscMix=(.36, .46), drvMid=(-.8, -.5), drvTreble=(.2, .5), drvBass=(.2, .5), oscAWarp=(.05, .3)))
rec('Gitarre', 'Doomgitarre', 'Metal', 6, 33, 2, 'fuzz schwer tief', **axe(oscMix=(.36, .5), drvType=FUZZ, drvCab=VINTAGE, drvGain=(.5, .85), drvBass=(.2, .5), drvMid=(-.1, .3), drvTreble=(-.3, .1), oscAWave=(.3, .5), ampR=.25, gateRel=250, reverbMix=(.05, .16), reverbType=2, reverbSize=(.4, .7)))
rec('Gitarre', 'Metal-Lead', 'Metal', 8, 69, 1.4, 'solo singend verzerrt', **axe(voiceMode=LEGATO, glide=(.02, .06), uniVoices=1, oscAWarp=(0, .04), drvGain=(.5, .75), drvMid=(.1, .45), drvCab=[VINTAGE, MODERN], lfoPitch=(.35, .5), lfoRate=(4.8, 6), lfoDelay=(.35, .7), delayMix=(.12, .28), delayDiv=[D8, D8D, D4], delayType=[0, 1], delayPing=1, reverbMix=(.08, .2), reverbType=[2, 3], reverbSize=(.4, .7)))
rec('Gitarre', 'Zwillingslead', 'Metal', 5, 64, 1.2, 'solo doppelt terz', **axe(oscBSemi=[3, 4, 5], oscMix=(.4, .5), drvGain=(.35, .5), drvMid=(.1, .4), drvCab=VINTAGE, delayMix=(.08, .2), delayDiv=[D8, D8D], reverbMix=(.08, .18), reverbType=2, reverbSize=.55))
rec('Gitarre', 'Obertonschrei', 'Metal', 5, 57, .9, 'pinch harmonic schrill', **axe(uniVoices=1, oscAWave=(.9, 1), oscAOct=[1, 2], oscASemi=[0, 7], oscAWarp=0, drvGain=(.7, .95), drvTreble=(.2, .5), drvMid=(.2, .5), lfoPitch=(.4, .7), lfoRate=(5, 6.5), lfoDelay=(.1, .3), delayMix=(.05, .18), reverbMix=(.05, .15), reverbType=3))
rec('Gitarre', 'Düsterclean', 'Metal', 6, 52, 1.6, 'clean intro düster', **axe(drvType=[WARMAMP, TUBE], drvGain=(.05, .25), drvCab=COMBO, drvMid=(-.2, .1), gateOn=0, uniWidth=(.5, .9), oscAWarp=(.02, .12), oscAWave=(.35, .6), ampR=(.2, .5), chorusMix=(.2, .5), delayMix=(.08, .25), delayType=1, reverbMix=(.18, .35), reverbType=[2, 3], reverbSize=(.5, .8)))
def lowaxe(**k):
    return axe(**{**dict(uniVoices=1, uniWidth=0, oscBType=0, oscBWave=SINE, oscBWarp=0, oscBSemi=0, oscBFine=0, oscMix=(.12, .3), drvType=TUBE, drvCab=BASSCAB, drvGain=(.45, .8), drvMix=(.6, .85), drvMid=(-.1, .3), drvBass=(0, .3), drvTreble=(0, .4), gateThr=-60, compOn=1, compThr=-22, compRatio=4, compAtk=(8, 18), compGain=2), **k})
rec('Bass', 'Metalbass', 'Metal', 7, 28, .9, 'plektrum knurrig verzerrt', **lowaxe(drvType=[TUBE, CRUNCH], oscAWave=(.5, .75)))
rec('Bass', 'Djentbass', 'Metal', 6, 26, .5, 'klirrend tight modern', **lowaxe(drvType=[CRUNCH, HIGHGAIN], drvGain=(.25, .5), oscAWave=(.75, .95), oscAWarp=(.1, .3), oscANoise=(.5, .9), drvTreble=(.3, .7), drvMix=(.5, .7)))
rec('Bass', 'Fuzzbass', 'Metal', 6, 28, 1.2, 'fuzz dreckig breit', **lowaxe(drvType=FUZZ, drvGain=(.4, .8), drvMix=(.55, .8), oscAWave=(.35, .6), drvTreble=(-.2, .2)))
rec('Bass', 'Fingerbass', 'Metal', 5, 28, .9, 'rund röhre tragend', **lowaxe(drvType=[WARMAMP, TUBE], drvGain=(.2, .45), oscAWave=(.2, .42), oscANoise=(0, .1), drvTreble=(-.3, .1), oscMix=(.2, .38)))
rec('Bass', 'Dämpfbass', 'Metal', 6, 28, .25, 'abgedämpft tight', **lowaxe(drvType=[CRUNCH, TUBE], oscAWarp=(.45, .65), oscANoise=(.3, .6), drvGain=(.4, .7)))


# ------------------------------------------------------------------------------------------- finishing rules for every sound
ROOMY = {'Publikum', 'Gong', 'Holzschlag'}                      # percussion that needs its room
DIFFUSE = {'Pad', 'Atmosphäre', 'Strings', 'Stimmen & Chor', 'FX', 'Riser & Impact', 'Rhythmisch'}   # wide by short echoes: fine for long sounds
DRUMS = {'Kick', 'Snare', 'Clap', 'Hi-Hat', 'Becken', 'Percussion'}

def finish(cat, noun, tags, p):
    """Drums come dry: a small room on a hi-hat or snare reads as early reflections and spoils the attack.
    Returns the level change (dB) that keeps the sound as loud as before."""
    if p.get('fxWidth', 0) > 0 and cat in DIFFUSE: p['fxWidthMode'] = 1
    if cat not in DRUMS or noun in ROOMY: return 0.0
    if cat == 'Snare' and p.get('burstHits', 1) > 1: p['burstHits'] = 1
    m = p.get('reverbMix', .12)
    if 'gated' in tags:
        p.update(reverbType=3, reverbSize=min(.35, p.get('reverbSize', .3)), reverbCut=250); return 0.0
    if m <= .001: return 0.0
    import math
    for k in ('reverbSize', 'reverbDamp'): p.pop(k, None)
    p['reverbMix'] = 0
    return 6.02 + 20 * math.log10(1 - .35 * m)
