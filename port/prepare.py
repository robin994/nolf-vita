"""Generate ARM versions without modifying the input source tree."""
from pathlib import Path
src = Path("upstream/nolf/src/modern/render")
out = Path("build/generated")
out.mkdir(parents=True, exist_ok=True)
main = (src/"mr_main.cpp").read_text()
a = main.index("static void mr_InitLock")
b = main.index("MRLock::MRLock",a)
main = main[:a]+"""static void mr_InitLock() {
    static const bool ready = (InitializeCriticalSection(&s_csLock), true);
    (void)ready;
}

"""+main[b:]
(out/"mr_main.cpp").write_text(main)
server = src.parents[1]/"engine/server"
stream = (server/"basestream.cpp").read_text().replace('#include "servermgr.h"', '#include "ltcodes.h"')
stream = stream.replace('if (nLen == 0)\n\t{\n\t\tpStr[0] = 0;', 'if (nLen == 0)\n\t{\n\t\tif (maxBytes) pStr[0] = 0;')
(out/"stream.cpp").write_text(stream)
# Keep the original command scheduler, tokenizer and objective list.
game=src.parents[1]/'game'
console=(server/'console.cpp').read_text()
tokens=console[console.index('#define PARSE_DONE'):console.index('\n}',console.index('int parse_Command('))+2]
next_cmd=console[console.index('int CommandParser::Next()'):console.index('\n}',console.index('int CommandParser::Next()'))+2]
cmd=(game/'ObjectDLL/CommandMgr.cpp').read_text()
cmd=cmd[cmd.index('CCommandMgr* g_pCmdMgr'):cmd.index('void CCommandMgr::Save(')]
cmd=cmd.replace('vsprintf(pMsg, msg, marker)','vsnprintf(pMsg, sizeof(pMsg), msg, marker)')
(out/'commands.inc').write_text(tokens+'\n'+next_cmd.replace('CommandParser::','ConParse::').replace('m_ArgPointers','m_Args')+'\n'+cmd)
objs=(game/'Shared/Objectives.h').read_text()
(out/'objectives.inc').write_text(objs[objs.index('#define MAX_OBJECTIVES'):objs.index('    inline void Save')]+objs[objs.index('    uint32  dwObjectives'):objs.rindex('#endif')])
import re
rc=(game/'ClientRes/ClientRes.rc').read_text(encoding='latin1')
(out/'labels.inc').write_text(''.join(f'case {id}: return "{text}";\n' for id,text in re.findall(r'IDS_MISSION_OBJ_(50[01]\d)\s+"([^"]+)"',rc)))
weapon=(game/'Shared/WeaponMgr.cpp').read_text()
header=(game/'Shared/WeaponMgr.h').read_text()
path=header[header.index('struct WeaponPath'):header.index('\n};',header.index('struct WeaponPath'))+3]
a=weapon.index('void CWeaponMgr::CalculateWeaponPath')
(out/'weapon.inc').write_text(path+'\n'+weapon[a:weapon.index('\n}',a)+2])
states=(game/'ObjectDLL/AIHumanState.cpp').read_text()
a=states.index('void CAIHumanStateAssassinate::Update()')
(out/'assassinate.inc').write_text(states[a:states.index('\n}',a)+2])
door=(game/'ObjectDLL/Door.cpp').read_text()
rotating=(game/'ObjectDLL/RotatingDoor.cpp').read_text()
def method(text,signature):
    start=text.index(signature)
    return text[start:text.index('\n}',start)+2]+'\n'
(out/'doors.inc').write_text(method(door,'LTFLOAT GetDoorWaveValue(')+
    method(door,'void Door::CalculateNewPos(')+method(rotating,'LTBOOL RotatingDoor::CalcAngle('))
sense=(game/'ObjectDLL/AISense.cpp').read_text()
(out/'sense.inc').write_text(method(sense,'void CAISense::IncreaseStimulation(')+
    method(sense,'void CAISense::DecreaseStimulation('))
movement=(game/'ObjectDLL/AIMovement.cpp').read_text()
target=(game/'ObjectDLL/AITarget.cpp').read_text()
(out/'human.inc').write_text(method(movement,'LTBOOL CAIMovementHuman::Update()')+
    method(target,'void CAITarget::UpdateShootPosition('))
physics=Path('upstream/nolf/src/engine/server/commonphysics.cpp').read_text()
(out/'physics.inc').write_text(method(physics,'int phys_ComputeFrameMove('))
pathmgr=(game/'ObjectDLL/AIPathMgr.cpp').read_text()
volume=(game/'ObjectDLL/AIVolume.cpp').read_text()
(out/'path.inc').write_text(method(volume,'LTBOOL CAIVolume::Inside(')+
    pathmgr[pathmgr.index('struct CompareVolumeDistance'):pathmgr.index('// Globals')]+
    method(pathmgr,'LTBOOL CAIPathMgr::FindPath(CAI* pAI, const LTVector& vPosSrc')+
    method(pathmgr,'void CAIPathMgr::ReversePath('))
# Keep the original intersection calculation except when the segment is
# parallel to the connection plane. The original quotient can then be NaN.
build_path=method(pathmgr,'void CAIPathMgr::BuildPath(')
build_path=build_path.replace('vW.Norm();','if(vW.MagSqr()>0)vW.Norm();')
build_path=build_path.replace('vIntersectionPoint = vQ +', 'vIntersectionPoint = fabsf(vW.Dot(vv))<.00001f ? vP : vQ +')
neighbor=method(volume,'void CAIVolumeNeighbor::Init(')
neighbor=neighbor.replace('vThisCenterDir.Norm();','if(vThisCenterDir.MagSqr()>0)vThisCenterDir.Norm();')
(out/'portals.inc').write_text(neighbor+build_path)
