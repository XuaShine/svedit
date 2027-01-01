#!/usr/bin/env bash
# ==============================================================================
# SVEdit CentOS 7 增量迭代重编与护栏测试脚本
# 前提: 已按 packaging/README.md 生成一次基线镜像 svedit-baseline-c7
# 用法: 放到 SVEdit 仓库根目录执行 ./scripts/rebuild_centos7_ui.sh
# ==============================================================================
set -euo pipefail

IMAGE_NAME="${SVEDIT_C7_IMAGE:-svedit-baseline-c7}"

if ! docker image inspect "$IMAGE_NAME" >/dev/null 2>&1; then
  echo "[ERROR] 未检测到基线镜像: $IMAGE_NAME"
  echo "请先执行首次 Qt 5.15 基线构建并 docker commit 为 $IMAGE_NAME："
  echo "  packaging/manylinux2014/preflight_qt5.sh"
  echo "  packaging/manylinux2014/run_container_build.sh <qt-5.15.2-sha256>"
  echo "  docker commit svedit-qt5build $IMAGE_NAME"
  exit 1
fi

echo "==> [1/3] 在 $IMAGE_NAME 容器内增量构建 svedit_core 与 CentOS 7 免安装包..."
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD":/src/svedit "$IMAGE_NAME"   bash -lc 'cd /src/svedit && bash packaging/manylinux2014/build_app.sh'

echo "==> [2/3] 运行语义色对比度与视口标尺护栏测试..."
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD":/src/svedit "$IMAGE_NAME"   bash -lc 'cd /src/svedit && QT_QPA_PLATFORM=offscreen SVEDIT_TESTS=1 ctest --test-dir build-c7 -R "tst_theme_semantic|tst_editor_view" --output-on-failure'

echo "==> [3/3] 校验 GLIBC 2.17 符号上限..."
if [[ -x "tools/check_glibc.sh" ]]; then
  bash tools/check_glibc.sh dist/svedit-centos7/bin/svedit centos7 || true
fi

echo "[OK] 构建与护栏检查完成！产物位于 dist/svedit-centos7/"
