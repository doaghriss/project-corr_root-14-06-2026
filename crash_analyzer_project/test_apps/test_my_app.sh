#!/bin/bash
# test_my_app.sh — Automated test for my_app crashes
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
CORES_DIR="$PROJECT_ROOT/coredumps_input"
OUTPUT_DIR="$PROJECT_ROOT/analyzer_output"
MY_APP="$SCRIPT_DIR/my_app"

echo "╔════════════════════════════════════════════════════════════╗"
echo "║  Automated Test: my_app with 12 Unique Crashes            ║"
echo "╚════════════════════════════════════════════════════════════╝"

# 1. Check binary exists
if [[ ! -x "$MY_APP" ]]; then
    echo "❌ my_app not found or not executable. Compile first:"
    echo "   cd $SCRIPT_DIR && g++ -g -O0 -o my_app my_app.cpp"
    exit 1
fi

# 2. Setup coredumps
echo ""
echo "🔧 Setting up coredumps..."
ulimit -c unlimited
mkdir -p "$CORES_DIR"
sudo sh -c "echo '$CORES_DIR/core.%e.%p.%t' > /proc/sys/kernel/core_pattern" 2>/dev/null || true
sudo chown -R $USER:$USER "$CORES_DIR" 2>/dev/null || true

# 3. Clean old cores
echo "🧹 Cleaning old core files..."
rm -f "$CORES_DIR/core.my_app.*"
rm -f "$OUTPUT_DIR/analysis_report.csv"

# 4. Run all crashes
echo ""
echo "🚀 Running all 12 crashes..."
"$MY_APP" --all

# 5. Wait a bit for cores to be written
sleep 2

# 6. Count generated cores
CORE_COUNT=$(find "$CORES_DIR" -maxdepth 1 -name "core.my_app.*" | wc -l)
echo ""
echo "📊 Generated $CORE_COUNT core files in $CORES_DIR"

# 7. Fix permissions
sudo chown $USER:$USER "$CORES_DIR"/core.my_app.* 2>/dev/null || true
sudo chmod 644 "$CORES_DIR"/core.my_app.* 2>/dev/null || true

# 8. Run analyzer
echo ""
echo "🔍 Running crash_analyzer..."
cd "$PROJECT_ROOT"
./input_analyzer "$CORES_DIR" "$MY_APP"

# 9. Show results
echo ""
echo "📈 Results:"
if [[ -f "$OUTPUT_DIR/analysis_report.csv" ]]; then
    echo "   ✅ analysis_report.csv generated"
    echo "   📊 Unique crash types found:"
    tail -n +2 "$OUTPUT_DIR/analysis_report.csv" | cut -d',' -f2 | sort -u | sed 's/^"//;s/"$//' | while read -r type; do
        count=$(grep -c "\"$type\"" "$OUTPUT_DIR/analysis_report.csv" || echo 0)
        echo "      - $type: $count occurrence(s)"
    done
else
    echo "   ❌ analysis_report.csv not generated"
fi

echo ""
echo "🎉 Test complete!"
echo "   Launch dashboard: cd $PROJECT_ROOT && streamlit run dashboard/app_dash.py"