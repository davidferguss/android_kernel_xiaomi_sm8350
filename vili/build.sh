#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Builds the kernel, the device tree and every module of vili.
# TOOLS=<a KERNEL.PLATFORM.5.0 checkout> [J=jobs] vili/build.sh [kernel] [bazel] [modules] [dist]
set -eo pipefail
TOP=$(cd "$(dirname "$0")/.." && pwd); KP=$TOP/kernel_platform; SOC=$KP/soc-repo; OUT=$TOP/out
V=$OUT/vendor; MP=$OUT/modules_prepare; SYM=$OUT/soc-modules.symvers; LOG=$OUT/logs; J=${J:-$(nproc)}
D=$KP/out/msm-kernel-lahaina-perf/dist; C=$KP/bazel-cache
export GIT_TERMINAL_PROMPT=0
mkdir -p "$LOG"

# The build tools are not part of this repository
if [ ! -e "$KP/prebuilts" ]; then
	[ -d "$TOOLS/prebuilts" ] || { echo "Set TOOLS to a KERNEL.PLATFORM.5.0 checkout, see vili/README.md"; exit 1; }
	for x in bootable common-modules external prebuilts system test tools MODULE.bazel WORKSPACE.bzlmod; do
		cp -a --reflink=auto "$TOOLS/$x" "$KP/$x"
	done
fi
# Qualcomm's own ones, at the revisions of KERNEL.PLATFORM.5.0.r48-00400
clo() {
	[ ! -e "$KP/$2/.git" ] || return 0
	git init -q "$KP/$2"; git -C "$KP/$2" fetch -q --depth 1 "https://git.codelinaro.org/clo/la/$1.git" $3; git -C "$KP/$2" checkout -q FETCH_HEAD
}
clo kernel/build build/kernel af73dd2482b6e6d4ea181f378a4b49fb7970655f
clo kernel_platform/build/bazel_common_rules build/bazel_common_rules 17ed69d097b3ea08d86ee93d3c898f9b9cc304b4
clo kernel_platform/external/bazel-contrib-rules_devicetree external/bazel-contrib-rules_devicetree 1664374016a47b392b1a16df5d460479975c3998
clo kernel_platform/external/dtc external/qcom-dtc 92532f48874eb59ba34f5d0e0df236fe0ffbfd1e

# The links Qualcomm's manifest makes
link() { [ -L "$KP/$2" ] || { mkdir -p "$(dirname "$KP/$2")"; ln -s "$1" "$KP/$2"; }; }
link common .source_date_epoch_dir
link soc-repo/build_with_bazel.py build_with_bazel.py
link soc-repo/bazel.WORKSPACE WORKSPACE
link soc-repo/device.bazelrc device.bazelrc
link ../soc-repo/qcom_build_extensions build/qcom_build_extensions
link ../build/kernel/kleaf/bazel.sh tools/bazel
for x in BUILD.bazel _setup_env.sh _wrapper_common.sh abi build_abl.sh build_module.sh build_utils.sh kleaf static_analysis; do link kernel/$x build/$x; done
for x in export_headers.py merge_dtbs.py merge_dtbs.sh prepare_vendor.sh; do link ../kernel/android/$x build/android/$x; done
for x in build-tools clang-tools kernel-build-tools; do link ../../prebuilts/$x build/prebuilts/$x; done
link ../kernel/build-tools/path build/build-tools/path
link ../../prebuilts/gcc/linux-x86/host/x86_64-linux-glibc2.17-4.8/sysroot build/build-tools/sysroot
mkdir -p "$KP/vendor/qcom/opensource"
for p in audio-kernel mm-drivers dataipa datarmnet datarmnet-ext; do ln -sfn ../../../../vendor/$p "$KP/vendor/qcom/opensource/$p"; done

kernel() {
	cd "$KP"; python3 build_with_bazel.py -t lahaina perf --skip abl --config=stamp
	# What the modules outside Bazel build against
	E=$(ls -d "$C"/bazel-cache/*/execroot/_main/bazel-out/k8-fastbuild/bin)
	rm -rf "$MP"; mkdir -p "$MP"
	tar -xzf "$E/common/kernel_aarch64_modules_prepare/modules_prepare_outdir.tar.gz" -C "$MP"
	c=$E/soc-repo/lahaina_perf_config/out_dir
	cp "$c/.config" "$MP/.config"; rm -rf "$MP/include/config"; cp -r "$c/include/config" "$MP/include/config"
	cp "$c/include/generated/autoconf.h" "$MP/include/generated/autoconf.h"
	cp "$E/common/kernel_aarch64/Module.symvers" "$MP/Module.symvers"
	cat "$D"/*_Module.symvers | sort -u > "$SYM"
}

bazel() {
	cd "$KP"
	for t in audio-kernel dataipa datarmnet; do
		k=build/kernel/kleaf/bzlmod/fake_modules
		tools/bazel --output_root="$C" --output_user_root="$C/bazel-cache" run --incompatible_sandbox_hermetic_tmp=false --noenable_workspace \
			--override_module=rules_kotlin=%workspace%/$k/rules_kotlin --override_module=protobuf=%workspace%/$k/protobuf \
			--override_module=rules_java=%workspace%/$k/rules_java \
			--symlink_prefix=/ --jobs="$J" //vendor/qcom/opensource/$t:lahaina_perf_modules_dist
	done
}

# mod <log name> <directory in vendor/> <Module.symvers it needs> <KCFLAGS> [make options]
mod() {
	local n=$1 d=$V/$2 s=$SYM k=$4 x; for x in $3; do s+=" $V/$x/Module.symvers"; done; shift 4
	make -C "$KP/common" O="$MP" ARCH=arm64 LLVM=1 LLVM_IAS=1 M="$d" KBUILD_EXTRA_SYMBOLS="$s" \
		KCFLAGS="-I$SOC/include -I$SOC/include/uapi $k" -j"$JM" "$@" modules > "$LOG/$n.log" 2>&1 ||
		{ echo "FAILED $n, see $LOG/$n.log"; return 1; }
	echo "built $n"
}
join() { local r=0 p; for p in $(jobs -p); do wait "$p" || r=1; done; return $r; }

modules() {
	export PATH=$KP/prebuilts/clang/host/linux-x86/clang-r536225/bin:$KP/prebuilts/build-tools/linux-x86/bin:$PATH
	export LD_LIBRARY_PATH=$KP/prebuilts/kernel-build-tools/linux-x86/lib64
	rm -rf "$V"; cp -a --reflink=auto "$TOP/vendor" "$V"
	mkdir -p "$V/qcom/opensource"; ln -sfn ../../securemsm-kernel "$V/qcom/opensource/securemsm-kernel"
	mkdir -p "$TOP/vendor/qcom/opensource"; ln -sfn ../../../out/vendor/securemsm-kernel "$TOP/vendor/qcom/opensource/securemsm-kernel"
	local m=vili-modules soc="-I$SOC/include -I$SOC/include/uapi" w=$V/wlan q=$V/wlan/qcacld-3.0 x
	local fence="-I$V/mm-drivers/hw_fence/include -I$V/mm-drivers/sync_fence/include"
	JM=$(((J + 3) / 4))
	for x in adsprpc btpower dspboot fpc_tee goodix_tee hwid ioncompat irspi subsys_compat synx usbrole video xiaomitouch mi_disp; do
		mod $x $m/$x "" "" &
	done
	mod nfc nfc-driver "" "" CONFIG_NXP_NFC_I2C=m &
	mod display display-drivers "" "" DISPLAY_ROOT="$V/display-drivers" CONFIG_ARCH_LAHAINA=y CONFIG_ARCH_YUPIK=y CONFIG_DRM_MSM=m \
		SOCINCLUDE="$soc $fence -I$V/mm-drivers/msm_ext_display/include" &
	mod graphics graphics-kernel "" "-I$KP/common/drivers/devfreq" KGSL_PATH="$V/graphics-kernel" CONFIG_ARCH_LAHAINA=y CONFIG_ARCH_YUPIK=y SOCINCLUDE="$soc $fence" &
	mod securemsm securemsm-kernel "" "" SSG_MODULE_ROOT="$V/securemsm-kernel" CONFIG_ARCH_LAHAINA=y CONFIG_DISABLE_TEST_MODULES=y CONFIG_QSEECOM=m SOCINCLUDE="$soc" &
	join
	mod fts_spi $m/fts_spi "$m/xiaomitouch $m/mi_disp" "" &
	mod mithermal $m/mithermal $m/mi_disp "" &
	mod btfmslim $m/btfmslim $m/btpower "" &
	mod cvp $m/cvp $m/synx "" &
	mod camera camera54/drivers $m/synx "-Wno-format -Wno-error" CONFIG_SPECTRA_CAMERA=m CONFIG_SPECTRA_ISP=y CONFIG_SPECTRA_SENSOR=y \
		CONFIG_SPECTRA_ICP=y CONFIG_SPECTRA_JPEG=y CONFIG_SPECTRA_CUSTOM=y CONFIG_MSM_GLOBAL_SYNX=m &
	mod cnss wlan/platform $m/hwid "-I$V/$m/compat -I$w/platform/inc -I$w/platform/cnss_utils -I$w/platform/cnss2 -I$w/platform/cnss_prealloc" \
		$(grep -E '^CONFIG_' "$w/platform/cnss2/lahaina_gki_defconfig") CONFIG_CNSS_UTILS=m CONFIG_CNSS_GENL=m SOCINCLUDE="$soc -I$SOC/arch/arm64/include" &
	join
	JM=$J mod wlan wlan/qcacld-3.0 wlan/platform "-I$w/platform/inc -I$w/inc-net -include $q/configs/kbuild_defines.h -include $q/configs/config_to_feature.h -include $q/configs/grep_defines_lahaina.h -Wno-macro-redefined -DWLAN_OPEN_SOURCE -Wno-error=missing-prototypes -Wno-error=unused-variable -Wno-error=unused-but-set-variable" \
		WLAN_ROOT="$q" WLAN_PROFILE=lahaina_gki_qca6490 MODNAME=wlan BUILD_DIAG_VERSION=y CONFIG_QCA_CLD_WLAN=m CONFIG_QCA_WIFI_ISOC=0 CONFIG_QCA_WIFI_2_0=1 QCA_WIFI_FTM_NL80211=y
}

dist() {
	local o=$OUT/dist b=$KP/prebuilts/kernel-build-tools/linux-x86/bin rel m f
	rm -rf "$o" "$OUT/sys" "$OUT/dep"; mkdir -p "$o/modules" "$OUT/sys"
	export PATH=$KP/prebuilts/clang/host/linux-x86/clang-r536225/bin:$PATH
	cp "$D/Image" "$D/System.map" "$D/lahaina-v2.1.dtb" "$D/vili-overlay.dtbo" "$o/"
	"$b/mkdtboimg" create "$o/dtbo.img" --page_size=4096 "$o/vili-overlay.dtbo"
	cp "$D"/*.ko "$KP"/out/target/product/lahaina/dlkm/lib/modules/*.ko "$o/modules/"
	cp "$(find "$C" -path '*/lahaina_perf_rmnet_mem/*' -name rmnet_mem.ko -print -quit)" "$o/modules/"
	find "$V" -name '*.ko' -exec cp -t "$o/modules/" {} +
	find "$o/modules" -name '*.ko' -print0 | xargs -0 -P"$J" -n8 llvm-strip --strip-debug
	# Google's modules are signed: whole, or the kernel refuses them
	tar -xzf "$D/system_dlkm_staging_archive.tar.gz" -C "$OUT/sys"
	find "$OUT/sys/lib" -name '*.ko' -exec cp -t "$o/modules/" {} +
	rel=$(llvm-strings "$o/Image" | sed -n 's/^Linux version \([^ ]*\) .*/\1/p' | head -1)
	grep -v '^#' "$TOP/vili/modules.load" > "$o/modules.load"
	for m in $(cat "$o/modules.load") wlan.ko; do [ -e "$o/modules/$m" ] || { echo "MISSING $m"; exit 1; }; done
	mkdir -p "$OUT/dep/lib/modules/$rel"; cp "$o/modules"/*.ko "$OUT/dep/lib/modules/$rel/"
	for m in qcom_edac tz_log_dlkm hdmi_dlkm mac80211 adsp_loader_dlkm; do rm -f "$OUT/dep/lib/modules/$rel/$m.ko" "$o/modules/$m.ko"; done
	"$b/depmod" -b "$OUT/dep" -e -F "$o/System.map" "$rel" 2> "$o/depmod.log" || true
	# Only what modules.load names reaches the phone, and first stage init stops at a module it can't load
	sed 's|[^ ]*/||g' "$OUT/dep/lib/modules/$rel/modules.dep" | awk -v l="$o/modules.load" '
		BEGIN { while ((getline m < l) > 0) have[m]; have["wlan.ko"] }
		{ sub(":", "", $1) } $1 in have { for (i = 2; i <= NF; i++) if (!($i in have)) { print "MISSING " $i ", needed by " $1; bad = 1 } }
		END { exit bad }' || exit 1
	echo "$rel: $(ls "$o/modules" | wc -l) modules, $(grep -c . "$o/depmod.log" || true) depmod warnings, in $o"
}

for s in ${@:-kernel bazel modules dist}; do echo "== $s $(date +%T)"; ( $s ); done
echo "== done $(date +%T)"
