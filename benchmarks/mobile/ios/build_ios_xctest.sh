#!/usr/bin/env bash
# Reproducible builder for physical iOS XCTest bundle (arm64 iPhoneOS, Firebase Test Lab ready)
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
IOS_DIR="$REPO_ROOT/benchmarks/mobile/ios"
CORPUS="${1:-$HOME/.gemini/antigravity/scratch/fast_palette/research_lab/corpus/audit_extra/bench_sizes}"
WORK="/tmp/fp_ios_build"
rm -rf "$WORK"
mkdir -p "$WORK/src" "$WORK/bench_sizes" "$WORK/FastPaletteiOSBench.xcodeproj"

cp "$REPO_ROOT/include/fast_palette.h" "$WORK/src/"
cp "$REPO_ROOT/src/"*.h "$REPO_ROOT/src/"*.c "$WORK/src/"
cp "$IOS_DIR/AppDelegate.swift" "$IOS_DIR/AppInfo.plist" "$IOS_DIR/TestInfo.plist" \
   "$IOS_DIR/BridgingHeader.h" "$IOS_DIR/FastPaletteiOSBenchTests.swift" "$WORK/"
cp "$CORPUS"/s01_tokyo_*.jpg "$CORPUS"/s01_tokyo_*.png "$WORK/bench_sizes/"

cat > "$WORK/FastPaletteiOSBench.xcodeproj/project.pbxproj" <<'EOF'
// !$*UTF8*$!
{
	archiveVersion = 1;
	classes = {};
	objectVersion = 56;
	objects = {
/* Begin PBXBuildFile section */
		AA0100010000000000000001 /* AppDelegate.swift in Sources */ = {isa = PBXBuildFile; fileRef = BB0100010000000000000001 /* AppDelegate.swift */; };
		AA0200010000000000000001 /* FastPaletteiOSBenchTests.swift in Sources */ = {isa = PBXBuildFile; fileRef = BB0200010000000000000001 /* FastPaletteiOSBenchTests.swift */; };
		AA0200020000000000000001 /* fast_palette.c in Sources */ = {isa = PBXBuildFile; fileRef = BB0200020000000000000001 /* fast_palette.c */; };
		AA0200030000000000000001 /* fp_quantize.c in Sources */ = {isa = PBXBuildFile; fileRef = BB0200030000000000000001 /* fp_quantize.c */; };
		AA0200040000000000000001 /* fp_oklab_pca.c in Sources */ = {isa = PBXBuildFile; fileRef = BB0200040000000000000001 /* fp_oklab_pca.c */; };
		AA0200050000000000000001 /* fp_jpeg.c in Sources */ = {isa = PBXBuildFile; fileRef = BB0200050000000000000001 /* fp_jpeg.c */; };
		AA0200060000000000000001 /* fp_syncdc.c in Sources */ = {isa = PBXBuildFile; fileRef = BB0200060000000000000001 /* fp_syncdc.c */; };
		AA0200070000000000000001 /* fp_png.c in Sources */ = {isa = PBXBuildFile; fileRef = BB0200070000000000000001 /* fp_png.c */; };
		AA0200080000000000000001 /* fp_extra_formats.c in Sources */ = {isa = PBXBuildFile; fileRef = BB0200080000000000000001 /* fp_extra_formats.c */; };
		AA0200090000000000000001 /* fp_ambil1.c in Sources */ = {isa = PBXBuildFile; fileRef = BB0200090000000000000001 /* fp_ambil1.c */; };
		AA0200100000000000000001 /* bench_sizes in Resources */ = {isa = PBXBuildFile; fileRef = BB0200100000000000000001 /* bench_sizes */; };
/* End PBXBuildFile section */

/* Begin PBXContainerItemProxy section */
		CC0100010000000000000001 /* PBXContainerItemProxy */ = {
			isa = PBXContainerItemProxy;
			containerPortal = PP0100010000000000000001 /* Project object */;
			proxyType = 1;
			remoteGlobalIDString = TT0100010000000000000001;
			remoteInfo = FastPaletteiOSBench;
		};
/* End PBXContainerItemProxy section */

/* Begin PBXFileReference section */
		BB0100010000000000000001 /* AppDelegate.swift */ = {isa = PBXFileReference; lastKnownFileType = sourcecode.swift; path = AppDelegate.swift; sourceTree = "<group>"; };
		BB0100020000000000000001 /* AppInfo.plist */ = {isa = PBXFileReference; lastKnownFileType = text.plist.xml; path = AppInfo.plist; sourceTree = "<group>"; };
		BB0100030000000000000001 /* TestInfo.plist */ = {isa = PBXFileReference; lastKnownFileType = text.plist.xml; path = TestInfo.plist; sourceTree = "<group>"; };
		BB0100040000000000000001 /* BridgingHeader.h */ = {isa = PBXFileReference; lastKnownFileType = sourcecode.c.h; path = BridgingHeader.h; sourceTree = "<group>"; };
		BB0200010000000000000001 /* FastPaletteiOSBenchTests.swift */ = {isa = PBXFileReference; lastKnownFileType = sourcecode.swift; path = FastPaletteiOSBenchTests.swift; sourceTree = "<group>"; };
		BB0200020000000000000001 /* fast_palette.c */ = {isa = PBXFileReference; lastKnownFileType = sourcecode.c.c; path = src/fast_palette.c; sourceTree = "<group>"; };
		BB0200030000000000000001 /* fp_quantize.c */ = {isa = PBXFileReference; lastKnownFileType = sourcecode.c.c; path = src/fp_quantize.c; sourceTree = "<group>"; };
		BB0200040000000000000001 /* fp_oklab_pca.c */ = {isa = PBXFileReference; lastKnownFileType = sourcecode.c.c; path = src/fp_oklab_pca.c; sourceTree = "<group>"; };
		BB0200050000000000000001 /* fp_jpeg.c */ = {isa = PBXFileReference; lastKnownFileType = sourcecode.c.c; path = src/fp_jpeg.c; sourceTree = "<group>"; };
		BB0200060000000000000001 /* fp_syncdc.c */ = {isa = PBXFileReference; lastKnownFileType = sourcecode.c.c; path = src/fp_syncdc.c; sourceTree = "<group>"; };
		BB0200070000000000000001 /* fp_png.c */ = {isa = PBXFileReference; lastKnownFileType = sourcecode.c.c; path = src/fp_png.c; sourceTree = "<group>"; };
		BB0200080000000000000001 /* fp_extra_formats.c */ = {isa = PBXFileReference; lastKnownFileType = sourcecode.c.c; path = src/fp_extra_formats.c; sourceTree = "<group>"; };
		BB0200090000000000000001 /* fp_ambil1.c */ = {isa = PBXFileReference; lastKnownFileType = sourcecode.c.c; path = src/fp_ambil1.c; sourceTree = "<group>"; };
		BB0200100000000000000001 /* bench_sizes */ = {isa = PBXFileReference; lastKnownFileType = folder; path = bench_sizes; sourceTree = "<group>"; };
		BB0300010000000000000001 /* FastPaletteiOSBench.app */ = {isa = PBXFileReference; explicitFileType = wrapper.application; includeInIndex = 0; path = FastPaletteiOSBench.app; sourceTree = BUILT_PRODUCTS_DIR; };
		BB0300020000000000000001 /* FastPaletteiOSBenchTests.xctest */ = {isa = PBXFileReference; explicitFileType = wrapper.cfbundle; includeInIndex = 0; path = FastPaletteiOSBenchTests.xctest; sourceTree = BUILT_PRODUCTS_DIR; };
/* End PBXFileReference section */

/* Begin PBXGroup section */
		GG0100010000000000000001 = {
			isa = PBXGroup;
			children = (
				BB0100010000000000000001 /* AppDelegate.swift */,
				BB0100020000000000000001 /* AppInfo.plist */,
				BB0100030000000000000001 /* TestInfo.plist */,
				BB0100040000000000000001 /* BridgingHeader.h */,
				BB0200010000000000000001 /* FastPaletteiOSBenchTests.swift */,
				BB0200020000000000000001 /* fast_palette.c */,
				BB0200030000000000000001 /* fp_quantize.c */,
				BB0200040000000000000001 /* fp_oklab_pca.c */,
				BB0200050000000000000001 /* fp_jpeg.c */,
				BB0200060000000000000001 /* fp_syncdc.c */,
				BB0200070000000000000001 /* fp_png.c */,
				BB0200080000000000000001 /* fp_extra_formats.c */,
				BB0200090000000000000001 /* fp_ambil1.c */,
				BB0200100000000000000001 /* bench_sizes */,
				GG0100020000000000000001 /* Products */,
			);
			sourceTree = "<group>";
		};
		GG0100020000000000000001 /* Products */ = {
			isa = PBXGroup;
			children = (
				BB0300010000000000000001 /* FastPaletteiOSBench.app */,
				BB0300020000000000000001 /* FastPaletteiOSBenchTests.xctest */,
			);
			name = Products;
			sourceTree = "<group>";
		};
/* End PBXGroup section */

/* Begin PBXNativeTarget section */
		TT0100010000000000000001 /* FastPaletteiOSBench */ = {
			isa = PBXNativeTarget;
			buildConfigurationList = CL0100020000000000000001 /* Build configuration list for PBXNativeTarget "FastPaletteiOSBench" */;
			buildPhases = (
				BP0100010000000000000001 /* Sources */,
			);
			buildRules = ();
			dependencies = ();
			name = FastPaletteiOSBench;
			productName = FastPaletteiOSBench;
			productReference = BB0300010000000000000001 /* FastPaletteiOSBench.app */;
			productType = "com.apple.product-type.application";
		};
		TT0100020000000000000001 /* FastPaletteiOSBenchTests */ = {
			isa = PBXNativeTarget;
			buildConfigurationList = CL0100030000000000000001 /* Build configuration list for PBXNativeTarget "FastPaletteiOSBenchTests" */;
			buildPhases = (
				BP0200010000000000000001 /* Sources */,
				BP0200020000000000000001 /* Resources */,
			);
			buildRules = ();
			dependencies = (
				DD0100010000000000000001 /* PBXTargetDependency */,
			);
			name = FastPaletteiOSBenchTests;
			productName = FastPaletteiOSBenchTests;
			productReference = BB0300020000000000000001 /* FastPaletteiOSBenchTests.xctest */;
			productType = "com.apple.product-type.bundle.unit-test";
		};
/* End PBXNativeTarget section */

/* Begin PBXProject section */
		PP0100010000000000000001 /* Project object */ = {
			isa = PBXProject;
			attributes = {
				BuildIndependentTargetsInParallel = 1;
				LastSwiftUpdateCheck = 1600;
				LastUpgradeCheck = 1600;
				TargetAttributes = {
					TT0100020000000000000001 = {
						TestTargetID = TT0100010000000000000001;
					};
				};
			};
			buildConfigurationList = CL0100010000000000000001 /* Build configuration list for PBXProject "FastPaletteiOSBench" */;
			compatibilityVersion = "Xcode 14.0";
			developmentRegion = en;
			hasScannedForEncodings = 0;
			knownRegions = (en);
			mainGroup = GG0100010000000000000001;
			productRefGroup = GG0100020000000000000001 /* Products */;
			projectDirPath = "";
			projectRoot = "";
			targets = (
				TT0100010000000000000001 /* FastPaletteiOSBench */,
				TT0100020000000000000001 /* FastPaletteiOSBenchTests */,
			);
		};
/* End PBXProject section */

/* Begin PBXResourcesBuildPhase section */
		BP0200020000000000000001 /* Resources */ = {
			isa = PBXResourcesBuildPhase;
			buildActionMask = 2147483647;
			files = (
				AA0200100000000000000001 /* bench_sizes in Resources */,
			);
			runOnlyForDeploymentPostprocessing = 0;
		};
/* End PBXResourcesBuildPhase section */

/* Begin PBXSourcesBuildPhase section */
		BP0100010000000000000001 /* Sources */ = {
			isa = PBXSourcesBuildPhase;
			buildActionMask = 2147483647;
			files = (
				AA0100010000000000000001 /* AppDelegate.swift in Sources */,
			);
			runOnlyForDeploymentPostprocessing = 0;
		};
		BP0200010000000000000001 /* Sources */ = {
			isa = PBXSourcesBuildPhase;
			buildActionMask = 2147483647;
			files = (
				AA0200010000000000000001 /* FastPaletteiOSBenchTests.swift in Sources */,
				AA0200020000000000000001 /* fast_palette.c in Sources */,
				AA0200030000000000000001 /* fp_quantize.c in Sources */,
				AA0200040000000000000001 /* fp_oklab_pca.c in Sources */,
				AA0200050000000000000001 /* fp_jpeg.c in Sources */,
				AA0200060000000000000001 /* fp_syncdc.c in Sources */,
				AA0200070000000000000001 /* fp_png.c in Sources */,
				AA0200080000000000000001 /* fp_extra_formats.c in Sources */,
				AA0200090000000000000001 /* fp_ambil1.c in Sources */,
			);
			runOnlyForDeploymentPostprocessing = 0;
		};
/* End PBXSourcesBuildPhase section */

/* Begin PBXTargetDependency section */
		DD0100010000000000000001 /* PBXTargetDependency */ = {
			isa = PBXTargetDependency;
			target = TT0100010000000000000001 /* FastPaletteiOSBench */;
			targetProxy = CC0100010000000000000001 /* PBXContainerItemProxy */;
		};
/* End PBXTargetDependency section */

/* Begin XCBuildConfiguration section */
		BC0100010000000000000001 /* Release */ = {
			isa = XCBuildConfiguration;
			buildSettings = {
				ALWAYS_SEARCH_USER_PATHS = NO;
				CLANG_ENABLE_MODULES = YES;
				CODE_SIGNING_ALLOWED = NO;
				CODE_SIGNING_REQUIRED = NO;
				CODE_SIGN_IDENTITY = "";
				GCC_C_LANGUAGE_STANDARD = c99;
				GCC_OPTIMIZATION_LEVEL = 3;
				IPHONEOS_DEPLOYMENT_TARGET = 16.0;
				SDKROOT = iphoneos;
				SWIFT_OPTIMIZATION_LEVEL = "-O";
				SWIFT_VERSION = 5.0;
				TARGETED_DEVICE_FAMILY = "1,2";
			};
			name = Release;
		};
		BC0200010000000000000001 /* Release */ = {
			isa = XCBuildConfiguration;
			buildSettings = {
				GENERATE_INFOPLIST_FILE = NO;
				INFOPLIST_FILE = AppInfo.plist;
				PRODUCT_BUNDLE_IDENTIFIER = com.libfastpalette.iosbench;
				PRODUCT_NAME = "$(TARGET_NAME)";
			};
			name = Release;
		};
		BC0300010000000000000001 /* Release */ = {
			isa = XCBuildConfiguration;
			buildSettings = {
				BUNDLE_LOADER = "$(TEST_HOST)";
				GENERATE_INFOPLIST_FILE = NO;
				HEADER_SEARCH_PATHS = "$(PROJECT_DIR)/src";
				INFOPLIST_FILE = TestInfo.plist;
				PRODUCT_BUNDLE_IDENTIFIER = com.libfastpalette.iosbench.tests;
				PRODUCT_NAME = "$(TARGET_NAME)";
				SWIFT_OBJC_BRIDGING_HEADER = BridgingHeader.h;
				TEST_HOST = "$(BUILT_PRODUCTS_DIR)/FastPaletteiOSBench.app/$(BUNDLE_EXECUTABLE_FOLDER_PATH)/FastPaletteiOSBench";
			};
			name = Release;
		};
/* End XCBuildConfiguration section */

/* Begin XCConfigurationList section */
		CL0100010000000000000001 /* Build configuration list for PBXProject "FastPaletteiOSBench" */ = {
			isa = XCConfigurationList;
			buildConfigurations = (BC0100010000000000000001 /* Release */);
			defaultConfigurationIsVisible = 0;
			defaultConfigurationName = Release;
		};
		CL0100020000000000000001 /* Build configuration list for PBXNativeTarget "FastPaletteiOSBench" */ = {
			isa = XCConfigurationList;
			buildConfigurations = (BC0200010000000000000001 /* Release */);
			defaultConfigurationIsVisible = 0;
			defaultConfigurationName = Release;
		};
		CL0100030000000000000001 /* Build configuration list for PBXNativeTarget "FastPaletteiOSBenchTests" */ = {
			isa = XCConfigurationList;
			buildConfigurations = (BC0300010000000000000001 /* Release */);
			defaultConfigurationIsVisible = 0;
			defaultConfigurationName = Release;
		};
/* End XCConfigurationList section */
	};
	rootObject = PP0100010000000000000001 /* Project object */;
}
EOF

# Create shared scheme for FastPaletteiOSBench with test target
mkdir -p "$WORK/FastPaletteiOSBench.xcodeproj/xcshareddata/xcschemes"
cat > "$WORK/FastPaletteiOSBench.xcodeproj/xcshareddata/xcschemes/FastPaletteiOSBench.xcscheme" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<Scheme LastUpgradeVersion = "1600" version = "1.7">
   <BuildAction parallelizeBuildables = "YES" buildImplicitDependencies = "YES">
      <BuildActionEntries>
         <BuildActionEntry buildForTesting = "YES" buildForRunning = "YES" buildForProfiling = "YES" buildForArchiving = "YES" buildForAnalyzing = "YES">
            <BuildableReference BuildableIdentifier = "primary" BlueprintIdentifier = "TT0100010000000000000001" BuildableName = "FastPaletteiOSBench.app" BlueprintName = "FastPaletteiOSBench" ReferencedContainer = "container:FastPaletteiOSBench.xcodeproj"/>
         </BuildActionEntry>
         <BuildActionEntry buildForTesting = "YES" buildForRunning = "NO" buildForProfiling = "NO" buildForArchiving = "NO" buildForAnalyzing = "NO">
            <BuildableReference BuildableIdentifier = "primary" BlueprintIdentifier = "TT0100020000000000000001" BuildableName = "FastPaletteiOSBenchTests.xctest" BlueprintName = "FastPaletteiOSBenchTests" ReferencedContainer = "container:FastPaletteiOSBench.xcodeproj"/>
         </BuildActionEntry>
      </BuildActionEntries>
   </BuildAction>
   <TestAction buildConfiguration = "Release" selectedDebuggerIdentifier = "" selectedLauncherIdentifier = "Xcode.IDEFoundation.Launcher.PosixSpawn" shouldUseLaunchSchemeArgsEnv = "YES">
      <Testables>
         <TestableReference skipped = "NO">
            <BuildableReference BuildableIdentifier = "primary" BlueprintIdentifier = "TT0100020000000000000001" BuildableName = "FastPaletteiOSBenchTests.xctest" BlueprintName = "FastPaletteiOSBenchTests" ReferencedContainer = "container:FastPaletteiOSBench.xcodeproj"/>
         </TestableReference>
      </Testables>
   </TestAction>
</Scheme>
EOF

echo "[1/2] Building physical arm64 iOS XCTest bundle with Xcode 16.4 (Release -O3)..."
xcodebuild build-for-testing \
  -project "$WORK/FastPaletteiOSBench.xcodeproj" \
  -scheme FastPaletteiOSBench \
  -configuration Release \
  -sdk iphoneos \
  -destination 'generic/platform=iOS' \
  -derivedDataPath "$WORK/dd" \
  CODE_SIGNING_ALLOWED=NO \
  CODE_SIGNING_REQUIRED=NO \
  CODE_SIGN_IDENTITY="" \
  | tail -n 20

echo "[2/3] Ad-hoc signing Frameworks, .xctest, and .app for Firebase Test Lab..."
APP="$WORK/dd/Build/Products/Release-iphoneos/FastPaletteiOSBench.app"
for fw in "$APP/Frameworks/"*.framework "$APP/Frameworks/"*.dylib; do
  [ -e "$fw" ] && codesign --force --sign - "$fw"
done
codesign --force --sign - "$APP/PlugIns/FastPaletteiOSBenchTests.xctest"
codesign --force --sign - "$APP"

echo "[3/3] Zipping Build/Products for Firebase Test Lab..."
rm -f /tmp/fp_ios_xctest.zip
(cd "$WORK/dd/Build/Products" && zip -qr /tmp/fp_ios_xctest.zip Release-iphoneos *.xctestrun)
ls -lh /tmp/fp_ios_xctest.zip
echo "IOS XCTEST BUNDLE READY: /tmp/fp_ios_xctest.zip"
