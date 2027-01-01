#!/usr/bin/env python3
"""Claude Code 훅: 세션 상태를 상태 표시기로 보낸다. 실패해도 Claude Code를 막지 않는다.

~/.claude/settings.json의 UserPromptSubmit, Notification, Stop, SessionEnd에 이 파일을 연결한다 (README 참고).
"""
import json, os, sys
from relay import load_config, send

STATE = {"UserPromptSubmit": "run", "Notification": "wait", "Stop": "done", "SessionEnd": "clear"}
try:
    d = json.load(sys.stdin)
    s = STATE.get(d.get("hook_event_name"))
    if s:
        send(load_config(), {"id": "claude-" + d["session_id"], "title": "Claude " + os.path.basename(d.get("cwd", "")), "state": s})
except (Exception, SystemExit):
    pass
