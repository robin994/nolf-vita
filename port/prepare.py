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
import json
labels=re.findall(r'(?m)^\s*IDS_MISSION_OBJ_(5\d{3})\s+"(.*)"',rc)
(out/'labels.inc').write_text(''.join(f'case {id}: return {json.dumps(text.replace(chr(34)*2,chr(34)))};\n' for id,text in labels))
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
# Retain the PC gadget damage filters and random intervals. Model,
# timer and inventory services are supplied by the Vita session.
lock=method((game/'ObjectDLL/Lock.cpp').read_text(),'void Lock::HandleGadgetMsg(')
pad=(game/'ObjectDLL/KeyPad.cpp').read_text()
handle=method(pad,'void KeyPad::HandleGadgetMsg(')
setup=method(pad,'void KeyPad::SetupDisabledState(')
(out/'lock_filter.inc').write_text(lock[lock.index('LTBOOL bProcess'):lock.index('if (!bProcess)')]+
    'return bProcess;\n')
(out/'lock_damage.inc').write_text('return '+lock.split('damage.fDamage')[1].split('=',1)[1].split(';')[0].strip()+';\n')
(out/'keypad.inc').write_text(handle[handle.index('if (pAmmo->eInstDamageType'):handle.rindex('}')])
(out/'decipher.inc').write_text(next(line.strip() for line in setup.splitlines() if 'm_DecipherTimer.Start(' in line)+'\n')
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

# Local gameplay uses live IDs. The savegame branch searches the PC's global
# object lists by persistent ID and is deliberately excluded from this path.
client = server.parent / 'lithtech'
mgr = (client/'clientmgr2.cpp').read_text()
lookup = (client/'clienttexmgr.cpp').read_text()
messages = (server/'servermessage.cpp').read_text()
read = method(messages, 'LTRESULT CMessageObjectHelper::ReadObjectID(')
read = read[:read.index('if (pMsg->Verify()')] + read[read.index('if (nID >='):]
read = read.replace('uint32 i;', '').replace('if (nID >=', 'if (nID == 0xffff || nID >=')
read = read.replace('*ppObject = (LTObject*)pEntry->m_pRecord;\n\t}', '*ppObject = (LTObject*)pEntry->m_pRecord;')
(out/'objects.inc').write_text(
    method(lookup,'void* tbl_GetObject(CClientMgrTexBankView* pClientMgr, uint16 nID)\n{')+
    method(mgr,'LTRESULT CClientMsgObjectHelper::ReadObjectID(')+
    method(mgr,'LTRESULT CClientMsgObjectHelper::WriteObjectID(')+
    method(messages,'LTRESULT CMessageObjectHelper::WriteObjectID(')+read)
strategy = (game/'ObjectDLL/AIHumanStrategy.cpp').read_text()
# Use ObjectDLL's face and wait decisions and the rotating-door state
# transitions. Shooting through a stuck door requires material surface flags
# and animation callbacks which are not available in the local server.
def door_strategy(name):
    return method(strategy,'LTBOOL CAIHumanStrategyFollowPath::Update'+name+'(')
opening=door_strategy('OpenDoors')
opening=opening[:opening.index('if ( bDoorsStuck || bDoorsLocked )')]+opening[opening.index('\n\t}\n\n\tif ( bDoorsOpening )'):]
opening=opening[:opening.index('if ( m_fStuckOnDoorTimer > 0.0f )')]+'return LTTRUE;\n}\n'
(out/'follow_doors.inc').write_text(door_strategy('FaceDoor')+door_strategy('WaitForDoors')+opening)
(out/'shoot.inc').write_text(''.join(method(strategy,'void CAIHumanStrategyShoot'+name+'(')
    for name in ['::Reload','::HandleFired','::Update','::UpdateReloading','::UpdateNeedsReload',
                 '::Aim','::Fire','Burst::HandleFired','Burst::UpdateFiring',
                 'Burst::CalculateBurst','Burst::UpdateAiming']))
move = (game/'ClientShellDLL/CMoveMgr.cpp').read_text(encoding='latin1')
controls = method(move,'void CMoveMgr::UpdateControlFlags(')+method(move,'void CMoveMgr::UpdateNormalControlFlags(')
definitions = ''
for file in ['CommandIDs.h','SharedMovement.h','ClientServerShared.h']:
    for line in (game/'Shared'/file).read_text(encoding='latin1').splitlines():
        match = re.match(r'#define\s+((?:COMMAND_ID_|BC_CFLG_|USRFLG_)\w+)\s+',line)
        if match and match[1] in controls:
            definitions+=line+'\n'
(out/'controls.inc').write_text(definitions+controls)

local = (server/'localdriver.cpp').read_text()
queue = local[local.index('class CLocalQueue\n'):local.index("// The base's default")]
queue = queue.replace('::operator delete(pData);','delete[] static_cast<uint8*>(pData);')
queue = queue.replace('m_Unknown00 = 0;', 'm_Unknown00 = m_Unknown08 = m_Len = 0; m_pRecvPrev = m_pRecvNext = nullptr;')
driver = ''.join(method(local,prefix+' CLocalDriver::'+name+'(') for prefix,name in [
    ('LTBOOL','Init'),('void','Term'),('void','Update'),('void','Connect'),
    ('LTBOOL','SendPacket'),('LTBOOL','ReceivePacket'),('void','_p6c'),
    ('void','_p70'),('void','_p74'),('void','_p78')])
driver = driver.replace('memset(pHolder, 0, sizeof(CLocalQueue));','')
(out/'localqueue.inc').write_text(queue)
(out/'localdriver.inc').write_text(driver)

# Use the counter and activation-limit portion of Trigger::Activate. EVT3
# stores pre-resolved commands. Audio and touch notification stay separate.
trigger = method((game/'ObjectDLL/Trigger.cpp').read_text(encoding='latin1'),'LTBOOL Trigger::Activate(')
(out/'activation.inc').write_text(trigger[trigger.index('if (++m_nCurrentActivation'):trigger.index('if (m_hstrActivationSound')])

# Keep the PC node selection loop, using the local DAT object adapter.
nodes=(game/'ObjectDLL/AINodeMgr.cpp').read_text(encoding='latin1')
(out/'training.inc').write_text(method(nodes,'CAINode* CAINodeMgr::FindNearestTrainingFailure('))

# Reuse ObjectDLL's thresholds, lock handling and ordered command delivery.
counter=(game/'ObjectDLL/EventCounter.cpp').read_text(encoding='latin1')
methods=''.join(method(counter,'void EventCounter::'+fn+'(')
                for fn in ('TriggerMsg','Increment','Decrement'))
methods=methods.replace('atol(parse.m_Args[1])','boundedSteps(parse.m_Args[1])')
methods=methods.replace('m_nCurVal++;','if (m_nCurVal == INT_MAX) return;\n    m_nCurVal++;')
for direction in ('Inc','Dec'):
    name='m_EventData[i].hstr'+direction+'ToValCmd'
    methods=methods.replace('if ('+name+')','if (!'+name+'.empty())')
    methods=methods.replace('char* pCmd = g_pLTServer->GetStringData('+name+')','const char* pCmd = '+name+'.c_str()')
(out/'counter.inc').write_text(methods)

# Camera gadget zoom thresholds and comparison logic from the PC client.
shell=(game/'ClientShellDLL/GameClientShell.cpp').read_text(encoding='latin1')
camera=method(shell,'LTBOOL CGameClientShell::InCameraGadgetRange(')
check=camera[camera.index('if (fDist <'):camera.rindex('}')]
for level in (1,2):
    key=f'SunZoomLevel{level}MaxDist'
    value=shell.split(f'"{key}", LTNULL, ')[1].split(')')[0]
    check=check.replace('g_vt'+key+'.GetFloat()',value)
(out/'camera.inc').write_text(check.replace('LTTRUE','true').replace('LTFALSE','false'))

# Use the PC CAI distance and field-of-view tests before the Vita BSP trace.
ai=(game/'ObjectDLL/AI.cpp').read_text()
utils=(game/'ObjectDLL/AIUtils.cpp').read_text()
start=ai.index('// Make sure it is close enough',ai.index('LTBOOL CAI::IsObjectPositionVisible('))
end=ai.index('/* HUH',start)
constants='\n'.join(line for line in utils.splitlines() if any(
    line.startswith('const LTFLOAT c_fFOV'+str(angle)+' ') for angle in (120,140,180)))
assert constants.count('const LTFLOAT')==3
(out/'vision.inc').write_text(constants+'\n'+ai[start:end]
    .replace('g_pAIButeMgr->GetSenses()->fNoFOVDistanceSqr','nearDistance*nearDistance')
    .replace('m_pSenseMgr->IsAlert()','alert')
    .replace('LTFALSE','false'))

# Keep the node progression, facing and wait task verbatim. Patrol chatter
# depends on the PC sound manager and is independent of route selection.
patrol=method(states,'void CAIHumanStatePatrol::Update()')
body=patrol[patrol.index('LTBOOL bGotoNextNode'):patrol.rindex('}')]
wait=method(states,'LTBOOL CAIHumanStatePatrol::UpdateTaskWait()')
(out/'patrol.inc').write_text(body)
(out/'patrol_wait.inc').write_text(wait[wait.index('{')+1:wait.rindex('}')])

# Velocity curves, rotation easing and cubic interpolation used by PC KeyFramer.
kf=(game/'ObjectDLL/KeyFramer.cpp').read_text()
shared=(game/'Shared/CommonUtilities.cpp').read_text()
curve=(src.parents[1]/'LT2/sdk/inc/ltbeziercurve.h').read_text()
(out/'keymath.inc').write_text(method(kf,'LTFLOAT GetKFWaveValue(')+
    ''.join(method(shared,'float WaveFn_'+name+'(') for name in ('Linear','Sine','SlowOff','SlowOn'))+
    curve[curve.index('inline void Bezier_Evaluate'):curve.index('// Returns the distance')])

# Camera yaw drives the renderer directly. Scanner targets come from the local world.
security=(game/'ObjectDLL/SecurityCamera.cpp').read_text(encoding='latin1')
rotation=method(security,'void SecurityCamera::UpdateRotation()')
rotation=rotation[:rotation.index('static LTVector')]+rotation[rotation.index('\n',rotation.index('g_pLTServer->SetObjectRotation')):]
(out/'rotation.inc').write_text(rotation.replace('SecurityCamera::UpdateRotation()', 'SecurityCamera::UpdateRotation(SecurityCamera* g_pLTServer)'))
scanner=method((game/'ObjectDLL/Scanner.cpp').read_text(encoding='latin1'),'CScanner::DetectState CScanner::UpdateDetect()')
scan=scanner[scanner.index('if (pChar || pScene)'):].replace('if (pChar || pScene)','if (visible)')
scan=scan[:scan.index('if (pChar)')]+'alarm=true;\n'+scan[scan.index('m_bCanProcessDetection = LTFALSE;'):]
(out/'scanner.inc').write_text(scan[:scan.rindex('}')])

# Preserve CMoveMgr's stop radius, velocity normalization and release.
pull=move[move.index('vel = m_vZipCordPos - myPos;'):]
(out/'zipcord.inc').write_text(pull[pull.index('if (vel.Mag()'):pull.index('\n\t}',pull.index('vel *= m_fZipCordVel;'))]+'\n')

# Keep the original body type and visibility gates against the local AI adapter.
senses=(game/'ObjectDLL/AISense.cpp').read_text(encoding='latin1')
body=method(senses,'LTBOOL CAISenseSeeAllyDeath::Update(')
(out/'see_body.inc').write_text(body.replace('CAISenseSeeAllyDeath::',''))

# Use ObjectDLL's event lifetime, weapon radius, silencer and distance tests.
heard=method(senses,'LTBOOL CAISenseHearEnemyWeaponFire::Update(')
heard=heard[heard.index('if (info.fTime'):heard.rindex('}')]
heard=heard.replace('g_pLTServer->GetTime()','s.time').replace('g_pWeaponMgr->GetWeapon(info.nWeaponId)','&s.fireSounds[info.nWeaponId]')
heard=heard.replace('VEC_DIST(info.vFiredPos, m_pAI->GetPosition())','distance(info.vFiredPos, observer.pos)')
(out/'hear_fire.inc').write_text(heard)

# AIGroup decides who receives the individual response and which teammates
# should skip a group reaction. The local adapter owns IDs and recording.
group=method((game/'ObjectDLL/AIGroup.cpp').read_text(encoding='latin1'),'void AIGroup::HandleSense(')
group=group[group.index('if ( !pAIMember )'):group.rindex('\n\t\t}')]
group=re.sub(r'const char\* szReaction.*?#endif','',group,flags=re.S)
(out/'group_reaction.inc').write_text(group)

# PlayerObj's single-player oxygen loss, recovery and choke damage.
player=(game/'ObjectDLL/PlayerObj.cpp').read_text(encoding='latin1')
air=method(player,'void CPlayerObj::UpdateAirLevel()')
constants=''.join('constexpr float '+key+'='+re.search(r'#define\s+'+key+r'\s+([0-9.f]+)',player)[1]+';\n'
                  for key in ('MAX_AIR_LEVEL','FULL_AIR_LOSS_TIME','FULL_AIR_REGEN_TIME'))
air=air[air.index('if (IsLiquid'):air.rindex('}')]
air=air.replace('IsLiquid(m_eContainerCode) && !m_damage.HasAirSupply()', 'submerged && !s.scuba')
air=air[:air.index('DamageStruct damage;')]+'choke += 5.0f*fDeltaTime;\n'+air[air.index('m_fDamageTime -='):]
(out/'air.inc').write_text(constants+air.replace('IsMultiplayerGame()', 'false'))

# Trigger scheduling. The local server supplies time, random values, touch
# notifications and a frame queue in place of ILTServer.
triggers=(game/'ObjectDLL/Trigger.cpp').read_text(encoding='latin1')
timed=method(triggers,'LTBOOL Trigger::Update(')
timed=timed[timed.index('if (m_bTimedTrigger)'):timed.index('// Attach the trigger')]
touch=method(triggers,'void Trigger::ObjectTouch(')
touch=touch[touch.index('if (fTime >= m_fLastTouchTime'):touch.rindex('}')]
delay=method(triggers,'void Trigger::UpdateDelayingActivate(')
delay=delay[delay.index('if (!m_bDelayingActivate)'):delay.rindex('}')]
for name,body in [('timed',timed),('touch',touch),('delay',delay)]:
    (out/('trigger_'+name+'.inc')).write_text(body.replace('LTFLOAT fTime = g_pLTServer->GetTime();','')
        .replace('DoTrigger(LTNULL, LTFALSE)','request(fTime,locked)')
        .replace('DoTrigger(hObj, LTTRUE)','accepted=true')
        .replace('GetRandom(', 'random.range(').replace('Activate();','due=true;')
        .replace('SetNextUpdate(0.001f);','return;').replace('LTTRUE','true').replace('LTFALSE','false'))

# Original named-point relocation, human floor policy and yaw timing.
human_ai=(game/'ObjectDLL/AIHuman.cpp').read_text(encoding='latin1')
teleport=method(ai,'void CAI::HandleTeleport(TeleportPoint*')
human_teleport=method(human_ai,'void CAIHuman::HandleTeleport(TeleportPoint*')
(out/'ai_teleport.inc').write_text(teleport.replace('CAI::','')+
    human_teleport.replace('CAIHuman::HandleTeleport','placeHuman').replace('CAI::',''))
face=method(ai,'LTBOOL CAI::FacePos(')
timing=face[face.index('m_fRotationTime ='):face.index('g_pLTServer->GetObjectRotation')]
human_header=(game/'ObjectDLL/AIHuman.h').read_text(encoding='latin1')
interp=next(line for line in human_header.splitlines() if 'GetRotationInterpolation(' in line)
threshold=next(line for line in utils.splitlines() if 'const LTFLOAT c_fFacingThreshhold' in line)
(out/'ai_turn.inc').write_text(threshold+'\n'+interp+'\nvoid begin(float fDpForward){\n'+timing+'}\n')

# Use the PC eligibility tests and nearest unlocked node searches verbatim.
node_src=(game/'ObjectDLL/AINode.cpp').read_text(encoding='latin1')
(out/'tactical_nodes.inc.generated').write_text(
    method(node_src,'CoverStatus CAINode::GetCoverStatus(')+
    method(node_src,'VantageStatus CAINode::GetVantageStatus(')+
    method(nodes,'CAINode* CAINodeMgr::FindNearestCoverFromThreat(')+
    method(nodes,'CAINode* CAINodeMgr::FindNearestVantageToThreat('))

# Cover time and animation-driven pistol movement. P5 handles the final
# sample without accessing the element beyond the movement table.
p5=(src.parent/'object/p5_fixes.cpp').read_text(encoding='latin1')
corner=movement[movement.index('static const float s_afPistolCornerRight'):movement.index('LTFLOAT GetMovementData(const float*')]
(out/'corner.inc').write_text(corner+
    method(p5,'static float P5_MovementSample(').replace('_isnan','std::isnan')+
    method(p5,'LTFLOAT P5_GetMovementData('))
strategy_src=(game/'ObjectDLL/AIHumanStrategy.cpp').read_text()
cover_update=method(strategy_src,'void CAIHumanStrategyCover::Update()')
(out/'cover_clock.inc').write_text(cover_update.replace('CAIHumanStrategyCover::','')
    .replace('CAIHumanStrategy::Update();','').replace('LTTRUE','true'))

# A shot counts as an attack for half a second when it passes near the guard.
fire_info=method(ai,'void CAI::UpdateTarget()')
fire_info=fire_info[fire_info.index("// If they've shot recently"):fire_info.rindex('}')]
(out/'under_fire.inc').write_text(fire_info.replace('m_pTarget->SetAttacking(LTTRUE);','return true;')
    .replace('g_pLTServer->GetTime()','now'))
