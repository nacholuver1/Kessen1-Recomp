import re
p='launcher.cpp'
s=open(p,encoding='utf-8').read()
def rep(old,new,count=1):
    global s
    assert s.count(old)>=1, old[:60]
    s=s.replace(old,new) if count==0 else s.replace(old,new,count)
rep('#include "ai_hud.h"\n#include "ai_movies.h"\n','')
rep('#include "hd_textures.h"\n','')
rep('kMovies, kAiMovies, kHdTextures, kVoice, kFps, kSmooth60, kVsync, kFrameGen, kDiag,','kMovies, kFps, kVsync, kDiag,')
rep('kButtonIcons, kMenuFont, kBattleHud, kRumble,','kRumble,')
rep('gSharpen, gFineDepth, gFarSoldiers, gBack','gSharpen, gFineDepth, gBack')
# labels
for k in ['kAiMovies','kHdTextures','kVoice','kSmooth60','kFrameGen','kButtonIcons','kMenuFont','kBattleHud']:
    s=re.sub(r'            case %s: return "[^"]*";\n'%k,'',s,count=1)
s=s.replace('            case gFarSoldiers: return "Far Soldiers";\n','')
s=s.replace('            case gFarSoldiers: return s.farSoldiers ? "On" : "Off";\n','')
s=s.replace('            case gFarSoldiers: return "More battle soldiers drawn in 3D, near and far. Off draws them as the PS2 did.";\n','')
s=s.replace('            case gFarSoldiers: s.farSoldiers = !s.farSoldiers; break;\n','')
# mainValue blocks
a=s.index('            case kHdTextures:\n                if (hdTexturesJobRunning())\n                    return "Making')
b=s.index('            case kWide2d: return s.wide2d ? "On" : "Off";')
s=s[:a]+s[b:]
for k in ['kSmooth60','kFrameGen','kButtonIcons']:
    pass
s=s.replace('            case kSmooth60: return s.smooth60 ? "On" : "Off";\n','')
s=s.replace('            case kFrameGen: return s.presentNewOnly ? "On" : "Off";\n','')
a=s.index('            case kButtonIcons:\n                return s.buttonIcons')
b=s.index('            case kCardBackup: return s.cardBackup ? "On" : "Off";')
s=s[:a]+s[b:]
# notes
a=s.index('            case kAiMovies:\n                if (aiMoviesJobRunning())\n                    { static')
b=s.index('            case kFps: return "Frames per second')
s=s[:a]+s[b:]
s=s.replace('            case kSmooth60: return "Adds an in-between','@@X')
s=re.sub(r'@@X[^\n]*\n','',s)
s=re.sub(r'            case kFrameGen: return "[^\n]*\n','',s)
a=s.index('            case kButtonIcons: return "Sharp button')
b=s.index('            case kCardBackup: return "Copies')
s=s[:a]+s[b:]
# changeMain
a=s.index('            case kVoice: s.voice = s.voice == "japanese"')
b=s.index('            case kWide2d: s.wide2d = !s.wide2d; break;')
s=s[:a]+s[b:]
s=s.replace('            case kSmooth60: s.smooth60 = !s.smooth60; break;\n','')
s=s.replace('            case kFrameGen: s.presentNewOnly = !s.presentNewOnly; break;\n','')
a=s.index('            case kButtonIcons:\n            {')
b=s.index('            case kCardBackup: s.cardBackup = !s.cardBackup; break;')
s=s[:a]+s[b:]
# job-finish blocks
a=s.index('            // The HD texture step finished')
b=s.index('            // ---- draw ----')
s=s[:a]+s[b:]
s=s.replace('        hdTexturesJobStop();\n        aiMoviesJobStop(); // the step needs the graphics card the game is about to use\n        if (result <= 0)\n            aiHudShutdown(); // quitting; a download carries on into the game otherwise\n','')
s=s.replace('"Kessen II PC"','"Kessen I PC"')
s=s.replace('glowTitle("KESSEN II"','glowTitle("KESSEN I"')
s=s.replace("The look follows Kessen II's own screens","The look follows Kessen's own screens")
open(p,'w',encoding='utf-8').write(s)
