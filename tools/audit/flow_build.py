"""Insert offline I/O probes into a fresh, generated staging tree only."""
from pathlib import Path
import shutil
import sys


def patch(root, name, replacements):
    path = root / name
    text = path.read_text(encoding='utf8')
    for old, new in replacements:
        if text.count(old) != 1:
            raise ValueError(f'Unexpected {name} near {old}')
        text = text.replace(old, new)
    path.write_text(text, encoding='utf8')


def build(root):
    if root.name != 'staged' or not (root / 'portable/Platform.hpp').is_file():
        raise ValueError('Need a fresh staged CMake build')
    shutil.copyfile(Path(__file__).with_name('flow_driver.inc'), root / 'portable/flow_driver.inc')
    patch(root, 'portable/Game.cpp', [
        ('EMSCRIPTEN_KEEPALIVE int th05_initialize()', '#include "flow_driver.inc"\nEMSCRIPTEN_KEEPALIVE int th05_initialize()'),
        ('    lastStep = ', '    if (flow_returned) return;\n    if (!ticks && flow_boot) flow_scene(game->m_curSchemeID);\n'
         '    flow_menu(game->m_curSchemeID);\n    lastStep = '),
        ('  g.m_playDifficulty=(stage==6)?4:1;', '  g.m_playDifficulty=(stage==6)?4:1; flow_options(g);'),
        ('  g.m_curPower=64;', '  g.m_curPower=flow_settings[6];'),
        ('game->m_curSchemeID=id;', 'game->m_curSchemeID=id; flow_scene(id);')])
    patch(root, 'Game/Stage/Stage.cpp', [
        ('return StepFrame(CCommonFunctionInput::GetAllKeyState());',
         'extern unsigned short flow_input(int,int);\n'
         '    unsigned key=flow_input(CGame::GVar().m_playStage, m_curFrame+1);\n'
         '    if (key==0xffff && !m_bQuit) return 0;\n'
         '    return StepFrame(key==0xffff ? 0 : key);'),
        ('if (original::TraceReplayActive() && original::Trace().carried.count("audit_menu_shot")',
         'if (std::getenv("TH04_FLOW_KEYS") || (original::TraceReplayActive() && original::Trace().carried.count("audit_menu_shot")'),
        ('original::Trace().carried.at("audit_menu_shot")==1) {',
         'original::Trace().carried.at("audit_menu_shot")==1)) {')])
    patch(root, 'Game/Stage/StageTrace.cpp', [
        (r'\"shot_hit_counter\":%u,', r'\"shot_hit_counter\":%u,\"burst_index\":%d,'),
        ('unsigned(m_pCharaBullet->m_originalHitCounter), m_powerOverflowLevel',
         'unsigned(m_pCharaBullet->m_originalHitCounter), m_pCharaBullet->m_burstIndex, m_powerOverflowLevel')])
    patch(root, 'Game/ED/Ending.cpp', [
        ('int CEnding::StartStaff()\n{', 'int CEnding::StartStaff()\n{\n    extern void flow_staff(); flow_staff();')])
    patch(root, 'Game/Stage/Dialogue/Dialogue.cpp', [
        ('if (original::TraceReplayActive()) FinishTraceReplay();',
         'if (std::getenv("TH04_FLOW_KEYS") || original::TraceReplayActive()) FinishTraceReplay();')])
    path = root / 'portable/Game.cpp'
    with path.open('a', encoding='utf8') as out:
        out.write('\nnamespace th5w { unsigned short flow_input(int s,int i){return flow_key(s,i);} void flow_staff(){flow_scene(15);} }\n')


if __name__ == '__main__':
    build(Path(sys.argv[1]).resolve())
