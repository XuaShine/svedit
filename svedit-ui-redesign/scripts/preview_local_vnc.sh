#!/usr/bin/env bash
# ==============================================================================
# SVEdit 本地零上传整体预览脚本（Docker CentOS 7 + Xvfb + x11vnc + noVNC）
# 作用:   不用每次传到远程 CentOS 7 服务器，直接在本机浏览器打开
#         http://localhost:6080/vnc.html 完整操作刚改完的真实 Qt 5.15 SVEdit！
# 用法:   在 SVEdit 仓库根目录执行:
#         ./scripts/preview_local_vnc.sh [可选：QSS文件路径]
# ==============================================================================
set -euo pipefail

IMAGE_NAME="${SVEDIT_C7_IMAGE:-svedit-baseline-c7}"
QSS_FILE="${1:-resources/styles/svedit_modern_light.qss}"
NOVNC_PORT="${SVEDIT_NOVNC_PORT:-6080}"

if ! docker image inspect "$IMAGE_NAME" >/dev/null 2>&1; then
  echo "[ERROR] 未找到基线镜像 $IMAGE_NAME，请先完成一次 Qt 5.15 基线容器构建。"
  exit 1
fi

echo "==> [1/2] 增量编译最新 UI 改动（约 15-40 秒）..."
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD":/src/svedit "$IMAGE_NAME" \
  bash -lc 'cd /src/svedit && bash packaging/manylinux2014/build_app.sh'

echo "==> [2/2] 启动本地 Xvfb + x11vnc + noVNC 真实预览容器..."
echo "    浏览器打开: http://localhost:${NOVNC_PORT}/vnc.html?autoconnect=true&resize=scale"
echo "    已开启 QSS 热重载: 修改 ${QSS_FILE} 保存即刻生效（按 Ctrl+C 退出预览）"

docker run --rm -it \
  -p "${NOVNC_PORT}:6080" \
  -v "$PWD":/src/svedit \
  -e DISPLAY=:99 \
  -e SVEDIT_DEV_QSS="/src/svedit/${QSS_FILE}" \
  "$IMAGE_NAME" \
  bash -lc '
    Xvfb :99 -screen 0 1440x900x24 -ac +extension GLX +render -noreset &
    sleep 0.8
    x11vnc -display :99 -nopw -forever -shared -rfbport 5900 >/tmp/x11vnc.log 2>&1 &
    if command -v websockify >/dev/null 2>&1; then
      websockify --web=/usr/share/novnc 6080 localhost:5900 >/tmp/novnc.log 2>&1 &
    else
      echo "[WARN] 镜像内未预装 novnc/websockify，可用本地 VNC 客户端连接 localhost:5900"
    fi
    cd /src/svedit/dist/svedit-centos7
    ./svedit --builtin-pinyin
  '
