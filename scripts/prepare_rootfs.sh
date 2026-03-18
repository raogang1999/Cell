#!/bin/bash
# 准备 Alpine 最小 rootfs（用于容器测试）
set -euo pipefail

ROOTFS_DIR="${1:-./rootfs/alpine}"

echo "[1/3] 创建 rootfs 目录: ${ROOTFS_DIR}"
mkdir -p "${ROOTFS_DIR}"

if command -v docker &> /dev/null; then
    echo "[2/3] 从 Alpine Docker 镜像导出文件系统"
    CID=$(docker create alpine:latest)
    docker export "${CID}" | tar -C "${ROOTFS_DIR}" -xf -
    docker rm "${CID}" > /dev/null

    echo "[3/3] 安装基础工具 (python3, coreutils)"
    sudo chroot "${ROOTFS_DIR}" apk add --no-cache python3 coreutils
else
    echo "[2/3] Docker 不可用，下载 Alpine minirootfs tarball"
    ARCH=$(uname -m)
    case "$ARCH" in
        x86_64)  ARCH="x86_64" ;;
        aarch64) ARCH="aarch64" ;;
        *) echo "不支持的架构: $ARCH"; exit 1 ;;
    esac
    URL="https://dl-cdn.alpinelinux.org/alpine/v3.19/releases/${ARCH}/alpine-minirootfs-3.19.1-${ARCH}.tar.gz"
    echo "  下载: ${URL}"
    curl -L -o /tmp/alpine-minirootfs.tar.gz "${URL}"
    tar -xzf /tmp/alpine-minirootfs.tar.gz -C "${ROOTFS_DIR}"
    rm /tmp/alpine-minirootfs.tar.gz

    echo "[3/3] 跳过包安装（无 Docker 模式）"
    echo "  如需安装额外包，请手动: sudo chroot ${ROOTFS_DIR} apk add python3"
fi

echo ""
echo "✓ rootfs 已就绪: ${ROOTFS_DIR}"
echo "  大小: $(du -sh "${ROOTFS_DIR}" | cut -f1)"
echo "  验证: sudo chroot ${ROOTFS_DIR} /bin/sh -c 'echo hello from rootfs'"
