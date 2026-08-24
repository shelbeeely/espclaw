#!/bin/bash
# ESPClaw 构建脚本 - Xteink X4 专用固件
# 用法: ./build.sh [action]

set -e

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m'

log_info() { echo -e "${GREEN}[INFO]${NC} $1"; }
log_warn() { echo -e "${YELLOW}[WARN]${NC} $1"; }
log_error() { echo -e "${RED}[ERROR]${NC} $1"; exit 1; }

# 帮助信息
show_help() {
    echo "ESPClaw 构建脚本 (Xteink X4 专用)"
    echo ""
    echo "用法: $0 [action]"
    echo ""
    echo "操作:"
    echo "  build    - 仅编译"
    echo "  flash    - 编译并烧录"
    echo "  monitor  - 打开串口监视器"
    echo "  menuconfig - 配置（会保存到 sdkconfig.xteink_x4）"
    echo "  all      - 编译、烧录、监视 (默认)"
    echo ""
    echo "示例:"
    echo "  $0 build      # 仅编译"
    echo "  $0 flash      # 编译并烧录"
    echo "  $0 menuconfig # 打开配置菜单"
    echo ""
    echo "配置持久化:"
    echo "  编辑 sdkconfig.user 文件保存 WiFi/API 等个人配置"
    exit 0
}

# 检查参数
if [ "$1" = "-h" ] || [ "$1" = "--help" ]; then
    show_help
fi

ACTION=${1:-all}
TARGET="esp32c3"
BOARD_CONFIG="sdkconfig.defaults.xteink_x4"
SDKCONFIG_FILE="sdkconfig.xteink_x4"

log_info "目标芯片: $TARGET"
log_info "板级配置: $BOARD_CONFIG"
log_info "SDK配置: $SDKCONFIG_FILE"

# 构建 SDKCONFIG_DEFAULTS（包含用户配置）
SDKDEFAULTS="${BOARD_CONFIG}"
if [ -f "sdkconfig.user" ]; then
    log_info "合并用户配置: sdkconfig.user"
    SDKDEFAULTS="${BOARD_CONFIG};sdkconfig.user"
fi

# IDF 通用参数（ESP-IDF 5.5 正确语法）
IDF_ARGS="-D SDKCONFIG=${SDKCONFIG_FILE} -D SDKCONFIG_DEFAULTS=\"${SDKDEFAULTS}\""

# 需要 FreeInk SDK 子模块
if [ ! -f "third_party/freeink-sdk/libs/hardware/BoardConfig/include/BoardConfig.h" ]; then
    log_error "third_party/freeink-sdk 子模块为空。请先运行: git submodule update --init --recursive"
fi
if [ ! -f "third_party/SdFat/src/SdFat.h" ]; then
    log_error "third_party/SdFat 子模块为空。请先运行: git submodule update --init --recursive"
fi

# 检测串口
detect_port() {
    for p in /dev/ttyACM* /dev/ttyUSB* /dev/cu.usbmodem* /dev/cu.usbserial*; do
        if [ -e "$p" ]; then
            echo "$p"
            return
        fi
    done
    echo ""
}

case "$ACTION" in
    menuconfig)
        log_info "打开配置菜单..."
        eval idf.py ${IDF_ARGS} menuconfig
        ;;
    build)
        log_info "开始编译..."
        eval idf.py ${IDF_ARGS} set-target "$TARGET"
        eval idf.py ${IDF_ARGS} build
        log_info "编译完成!"
        ;;
    flash)
        PORT=$(detect_port)
        if [ -z "$PORT" ]; then
            log_warn "未检测到串口设备"
            log_info "请手动指定: idf.py -p /dev/ttyXXX flash"
            exit 0
        fi
        log_info "检测到串口: $PORT"
        log_info "编译并烧录..."
        eval idf.py ${IDF_ARGS} set-target "$TARGET"
        eval idf.py ${IDF_ARGS} build
        eval idf.py ${IDF_ARGS} -p "$PORT" flash
        log_info "烧录完成!"
        ;;
    monitor)
        PORT=$(detect_port)
        if [ -z "$PORT" ]; then
            log_error "未检测到串口设备"
        fi
        log_info "启动串口监视器 (Ctrl+] 退出)..."
        eval idf.py ${IDF_ARGS} -p "$PORT" monitor
        ;;
    all)
        PORT=$(detect_port)
        if [ -z "$PORT" ]; then
            log_warn "未检测到串口设备，仅编译"
            log_info "开始编译..."
            eval idf.py ${IDF_ARGS} set-target "$TARGET"
            eval idf.py ${IDF_ARGS} build
            log_info "编译完成!"
            exit 0
        fi
        log_info "检测到串口: $PORT"
        log_info "编译、烧录、监视..."
        eval idf.py ${IDF_ARGS} set-target "$TARGET"
        eval idf.py ${IDF_ARGS} build
        eval idf.py ${IDF_ARGS} -p "$PORT" flash monitor
        ;;
    *)
        log_error "未知操作: $ACTION"
        echo "支持的操作: build, flash, monitor, menuconfig, all"
        exit 1
        ;;
esac
