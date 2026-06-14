#!/usr/bin/env python3
"""
Crash Analysis Dashboard - v5.0 (MODIFIED)
Modifications demandées:
1. Texte gris → noir clair
2. Graphiques: Distribution par type, Hiérarchie par signal
3. Métriques: Nombre de crashs par type
4. Crash List: suppression severity, fault_type → signal
5. Core Dumps: suppression size_mb, nouveau graphique
6. GDB Analysis → OPTION MANUELLE GDB
"""
import streamlit as st
import pandas as pd
import plotly.express as px
import plotly.graph_objects as go
from pathlib import Path
import subprocess
from datetime import datetime
from typing import Dict, List, Optional
import json
import re

# Page config
st.set_page_config(
    page_title="Crash Investigator",
    page_icon="🔍",
    layout="wide",
    initial_sidebar_state="expanded",
)

# ═══════════════════════════════════════════════════════════════════════════
#  MAPPINGS
# ═══════════════════════════════════════════════════════════════════════════
SIGNAL_TO_CODE: Dict[str, int] = {
    "SIGSEGV": 11, "SIGABRT": 6, "SIGFPE": 8,
    "SIGILL": 4, "SIGBUS": 7, "SIGKILL": 9,
    "SIGTRAP": 5, "SIGTERM": 15, "SIGHUP": 1,
    "SIGINT": 2, "SIGPIPE": 13, "SIGUSR1": 10,
    "SIGUSR2": 12, "SIGALRM": 14, "SIGCHLD": 17,
    "SIGCONT": 18, "SIGSTOP": 19, "SIGTSTP": 20,
    "SIGTTIN": 21, "SIGTTOU": 22, "SIGURG": 23,
    "SIGXCPU": 24, "SIGXFSZ": 25, "SIGVTALRM": 26,
    "SIGPROF": 27, "SIGWINCH": 28, "SIGIO": 29,
    "SIGPWR": 30, "SIGSYS": 31, "UNKNOWN": 0,
}

SIGNAL_TO_NAME: Dict[str, str] = {
    "SIGSEGV": "Segmentation Fault",
    "SIGABRT": "Abort Signal",
    "SIGFPE": "Division by Zero",
    "SIGILL": "Illegal Instruction",
    "SIGBUS": "Bus Error",
    "SIGKILL": "Kill Signal",
    "SIGTRAP": "Trap Signal",
    "SIGTERM": "Termination",
    "SIGHUP": "Hangup",
    "SIGINT": "Interrupt",
    "SIGPIPE": "Broken Pipe",
    "SIGUSR1": "User Signal 1",
    "SIGUSR2": "User Signal 2",
    "SIGALRM": "Alarm",
    "SIGCHLD": "Child Status",
    "SIGCONT": "Continue",
    "SIGSTOP": "Stop",
    "SIGTSTP": "Terminal Stop",
    "SIGTTIN": "Background Read",
    "SIGTTOU": "Background Write",
    "SIGURG": "Urgent IO",
    "SIGXCPU": "CPU Time Limit",
    "SIGXFSZ": "File Size Limit",
    "SIGVTALRM": "Virtual Alarm",
    "SIGPROF": "Profile Alarm",
    "SIGWINCH": "Window Resize",
    "SIGIO": "IO Available",
    "SIGPWR": "Power Fail",
    "SIGSYS": "Bad System Call",
    "UNKNOWN": "Unknown Signal",
}

CATEGORY_CODE_TO_NAME: Dict[int, str] = {
    0: "Segmentation Fault", 1: "Division by Zero",
    2: "Illegal Instruction", 3: "Stack Overflow",
    4: "Heap Corruption", 5: "Deadlock",
    6: "Assertion Failure", 7: "Random Math Fault",
    8: "System Call Failure", 9: "Access Violation",
    10: "Invalid Handle", 11: "Stack Buffer Overflow",
    12: "Bus Error", 13: "Double Free",
    14: "Use After Free", 15: "Abort Signal",
    16: "Kill Signal", 17: "Timeout",
}

SEVERITY_MAP: Dict[str, str] = {
    "SIGSEGV": "CRITICAL", "SIGABRT": "HIGH",
    "SIGFPE": "HIGH", "SIGILL": "HIGH",
    "SIGBUS": "CRITICAL", "SIGKILL": "HIGH",
    "SIGTRAP": "MEDIUM", "SIGTERM": "MEDIUM",
    "SIGHUP": "MEDIUM", "SIGINT": "LOW",
    "SIGPIPE": "LOW", "SIGUSR1": "LOW",
    "SIGUSR2": "LOW", "SIGALRM": "MEDIUM",
    "SIGCHLD": "LOW", "SIGCONT": "LOW",
    "SIGSTOP": "MEDIUM", "SIGTSTP": "MEDIUM",
    "UNKNOWN": "UNKNOWN",
}

COLORS = {
    "CRITICAL": "#dc3545", "HIGH": "#fd7e14",
    "MEDIUM": "#ffc107", "LOW": "#28a745",
    "UNKNOWN": "#6c757d"
}

# ═══════════════════════════════════════════════════════════════════════════
#  PATHS
# ═══════════════════════════════════════════════════════════════════════════
# ═══════════════════════════════════════════════════════════════════════════
#  PATHS - UNIVERSAL CONFIGURATION
# ═══════════════════════════════════════════════════════════════════════════
BASE = Path(__file__).parent.parent  # crash_analyzer_project root

# Check multiple possible locations for CSV files
CSV_PATHS = [
    BASE / "analyzer_output" / "analysis_report.csv",
    BASE / "simulator_output" / "crash_report.csv",
    BASE / "crash_data.csv",
    Path("/var/crash/analysis_report.csv"),  # System-wide crashes
    Path.home() / ".crash_analyzer" / "analysis_report.csv",
]

# Multiple possible core dump directories
CORE_DIRS = [
    BASE / "coredumps_input",
    BASE / "simulator_output" / "coredumps",
    Path("/var/crash"),
    Path("/tmp/cores"),
    Path.home() / ".local" / "share" / "coredumps",
]

# Find the first existing core directory
CORE_DIR = next((d for d in CORE_DIRS if d.exists()), BASE / "coredumps_input")

# Universal binary search - check multiple locations
BINARY_SEARCH_PATHS = [
    # Common build locations
    BASE.parent / "crash_simulator_project" / "build" / "bin",
    BASE / "build" / "bin",
    Path("/usr/bin"),
    Path("/usr/local/bin"),
    Path("/bin"),
]

# ═══════════════════════════════════════════════════════════════════════════
#  CSS - MODIFICATION 1: Texte noir clair au lieu de gris
# ═══════════════════════════════════════════════════════════════════════════
st.markdown("""
<style>
.metric-card {
    background: linear-gradient(135deg, #1e3a5f 0%, #2d6a9f 100%);
    padding: 1.2rem; border-radius: 10px; color: white; text-align: center;
}
.metric-value { font-size: 2.2rem; font-weight: 800; }
.metric-label { font-size: 0.85rem; opacity: 0.85; }
.sev-CRITICAL { background:#dc3545; color:white; padding:3px 8px; border-radius:4px; font-weight:700; display:inline-block; }
.sev-HIGH { background:#fd7e14; color:white; padding:3px 8px; border-radius:4px; font-weight:700; display:inline-block; }
.sev-MEDIUM { background:#ffc107; color:black; padding:3px 8px; border-radius:4px; font-weight:700; display:inline-block; }
.sev-LOW { background:#28a745; color:white; padding:3px 8px; border-radius:4px; font-weight:700; display:inline-block; }
.sev-UNKNOWN { background:#6c757d; color:white; padding:3px 8px; border-radius:4px; font-weight:700; display:inline-block; }

/* Texte noir clair pour tous les éléments */
.stMarkdown, .stCaption, .stCode, div[data-testid="stMetricValue"], 
div[data-testid="stMetricLabel"], .stDataFrame, .stSelectbox, .stButton {
    color: #2b2b2b !important;
}
</style>
""", unsafe_allow_html=True)

# ═══════════════════════════════════════════════════════════════════════════
#  DATA LOADING
# ═══════════════════════════════════════════════════════════════════════════
@st.cache_data(ttl=5)
def load_crash_data() -> pd.DataFrame:
    """Load crash data from CSV."""
    for csv_path in CSV_PATHS:
        if not csv_path.exists():
            continue
        try:
            df = pd.read_csv(csv_path)
            if df.empty:
                continue
            
            df = df.dropna(how='all')
            df = df.replace('', pd.NA).dropna(how='all')
            
            if 'fault_type' in df.columns:
                df['fault_type'] = df['fault_type'].astype(str).str.strip().str.upper()
                df['crash_type_code'] = df['fault_type'].map(SIGNAL_TO_CODE).fillna(0).astype(int)
                df['crash_type'] = df['fault_type'].map(SIGNAL_TO_NAME).fillna('Unknown')
                if 'severity' not in df.columns or df['severity'].isna().all():
                    df['severity'] = df['fault_type'].map(SEVERITY_MAP).fillna('UNKNOWN')
            
            elif 'crash_type_code' in df.columns:
                df['crash_type_code'] = pd.to_numeric(df['crash_type_code'], errors='coerce').fillna(0).astype(int)
                df['crash_type'] = df['crash_type_code'].map(CATEGORY_CODE_TO_NAME).fillna('Unknown')
                if 'severity' not in df.columns:
                    df['severity'] = 'MEDIUM'
            
            elif 'crash_type' in df.columns:
                df['crash_type'] = df['crash_type'].astype(str).str.strip()
                reverse_map = {v: k for k, v in CATEGORY_CODE_TO_NAME.items()}
                df['crash_type_code'] = df['crash_type'].map(reverse_map).fillna(0).astype(int)
                if 'severity' not in df.columns:
                    df['severity'] = 'MEDIUM'
            
            elif 'category' in df.columns:
                df['category'] = pd.to_numeric(df['category'], errors='coerce').fillna(0).astype(int)
                df['crash_type_code'] = df['category']
                df['crash_type'] = df['category'].map(CATEGORY_CODE_TO_NAME).fillna('Unknown')
                if 'category_name' in df.columns:
                    df['crash_type'] = df['category_name'].fillna(df['crash_type'])
                if 'severity' not in df.columns:
                    df['severity'] = 'MEDIUM'
            
            else:
                df['crash_type'] = 'Unknown'
                df['crash_type_code'] = 0
                if 'severity' not in df.columns:
                    df['severity'] = 'UNKNOWN'
            
            if 'timestamp' in df.columns:
                df['timestamp'] = pd.to_datetime(df['timestamp'], errors='coerce')
            
            return df
        except Exception as e:
            st.warning(f"⚠️ Error loading {csv_path.name}: {e}")
            continue
    
    return pd.DataFrame()

@st.cache_data(ttl=5)
def list_core_files() -> List[Dict]:
    """List available core dump files."""
    if not CORE_DIR.exists():
        return []
    
    cores = []
    try:
        for f in CORE_DIR.iterdir():
            if f.is_file() and 'core' in f.name.lower():
                cores.append({
                    'filename': f.name,
                    'modified': datetime.fromtimestamp(f.stat().st_mtime).strftime("%Y-%m-%d %H:%M:%S"),
                    'path': str(f)
                })
    except Exception as e:
        st.error(f"Error reading core directory: {e}")
    
    return sorted(cores, key=lambda x: x['modified'], reverse=True)

def find_binary(core_file: str = "") -> Optional[str]:
    """Auto-detect binary from core file or search common locations."""
    # Try to extract binary name from core file name
    if core_file:
        core_path = Path(core_file)
        filename = core_path.name
        
        # Pattern: core.<exe>.<pid>.<timestamp>
        import re
        match = re.match(r'core\.([^.]+)\.\d+\.\d+', filename)
        if match:
            exe_name = match.group(1)
            
            # Search for this executable
            for search_dir in BINARY_SEARCH_PATHS:
                if search_dir.exists():
                    candidate = search_dir / exe_name
                    if candidate.exists():
                        return str(candidate)
    
    # Fallback: search for common binaries
    common_binaries = [
        "crash_simulator",
        "python3",
        "firefox",
        "chrome",
        "gcc",
        "g++",
    ]
    
    for search_dir in BINARY_SEARCH_PATHS:
        if search_dir.exists():
            for binary in common_binaries:
                candidate = search_dir / binary
                if candidate.exists():
                    return str(candidate)
    
    return None

def analyze_core_with_gdb(core_path: str, binary_path: str = "") -> str:
    """Run GDB analysis on core file."""
    if not Path(core_path).exists():
        return f"❌ Error: Core file not found: {core_path}"
    
    try:
        if Path(core_path).stat().st_size == 0:
            return "❌ Error: Core file is empty"
    except Exception as e:
        return f"❌ Error accessing core file: {e}"
    
    if not binary_path:
        binary_path = find_binary() or ""
    
    cmd = ["gdb", "--batch", "-q", "-ex", "set pagination off"]
    if binary_path and Path(binary_path).exists():
        cmd.extend(["-ex", f"file {binary_path}"])
    
    result_text = f"✅ Using binary: {binary_path}\n" if binary_path else "⚠️ No binary specified.\n"
    
    cmd.extend([
        "-ex", "bt full",
        "-ex", "info registers",
        "-ex", "info signal",
        "-ex", "thread apply all bt",
        "-ex", "quit"
    ])
    cmd.append(core_path)
    
    try:
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
        output = result.stdout if result.stdout else result.stderr
        
        if not output or "not in executable format" in output:
            result_text += "⚠️ GDB could not analyze this core file.\n"
            result_text += "💡 Possible causes:\n"
            result_text += "   1. Binary was not compiled with -g (debug symbols)\n"
            result_text += "   2. Binary version doesn't match the core dump\n"
            result_text += "   3. Core file is corrupted\n"
        else:
            result_text += output
        
        return result_text
    except subprocess.TimeoutExpired:
        return "❌ GDB analysis timeout (30s limit)"
    except FileNotFoundError:
        return "❌ GDB not found. Install it: sudo apt install gdb"
    except Exception as e:
        return f"❌ Error running GDB: {e}"

# ═══════════════════════════════════════════════════════════════════════════
#  SIDEBAR
# ═══════════════════════════════════════════════════════════════════════════
with st.sidebar:
    st.title("🔍 Crash Investigator")
    auto_refresh = st.checkbox("Auto-refresh (5s)", value=False)
    
    if auto_refresh:
        st.caption("🔄 Auto-refreshing every 5 seconds")
    
    st.divider()
    
    if st.button("🔄 Refresh Now"):
        st.cache_data.clear()
        st.rerun()
    
    st.divider()
    
    df_stats = load_crash_data()
    st.metric("Total Crashes", len(df_stats) if not df_stats.empty else 0)
    
    core_files = list_core_files()
    st.metric("Core Files", len(core_files))
    
    st.divider()
    st.caption(f"📁 Core dir: {CORE_DIR}")
    st.caption(f"📁 CSV paths checked: {len(CSV_PATHS)}")
    st.caption("v5.0 - Modified version")

# ═══════════════════════════════════════════════════════════════════════════
#  MAIN CONTENT
# ═══════════════════════════════════════════════════════════════════════════
st.title("🔥 Crash Analysis Dashboard")
st.caption("Real-time crash monitoring with SIGSEGV & SIGABRT support")

df = load_crash_data()


# ═══════════════════════════════════════════════════════════════════════════
#  COULEURS FIXES PAR TYPE DE CRASH (cohérence entre graphiques)
# ═══════════════════════════════════════════════════════════════════════════
FIXED_COLORS = {
    "Segmentation Fault": "#1f77b4",   # Bleu
    "Division by Zero": "#ff7f0e",     # Orange
    "Illegal Instruction": "#2ca02c",  # Vert
    "Stack Overflow": "#d62728",       # Rouge
    "Heap Corruption": "#9467bd",      # Violet
    "Deadlock": "#8c564b",             # Marron
    "Assertion Failure": "#e377c2",    # Rose
    "Random Math Fault": "#7f7f7f",    # Gris
    "System Call Failure": "#bcbd22",  # Jaune-vert
    "Access Violation": "#17becf",     # Cyan
    "Invalid Handle": "#aec7e8",       # Bleu clair
    "Stack Buffer Overflow": "#ffbb78",# Orange clair
    "Bus Error": "#98df8a",            # Vert clair
    "Double Free": "#ff9896",          # Rouge clair
    "Use After Free": "#c5b0d5",       # Violet clair
    "Abort Signal": "#c49c94",         # Brun clair
    "Kill Signal": "#dbdb8d",          # Jaune
    "Timeout": "#9edae5",              # Cyan clair
    "Unknown": "#6c757d",              # Gris foncé
}

# Mapping Signal → Type de crash (pour utiliser les mêmes couleurs)
SIGNAL_COLOR_MAP = {
    "SIGSEGV": "#1f77b4",   # Segmentation Fault
    "SIGFPE": "#ff7f0e",    # Division by Zero
    "SIGILL": "#2ca02c",    # Illegal Instruction
    "SIGABRT": "#c49c94",   # Abort Signal
    "SIGBUS": "#98df8a",    # Bus Error
    "SIGKILL": "#dbdb8d",   # Kill Signal
    "SIGTRAP": "#aec7e8",   # Trap
    "SIGTERM": "#9edae5",   # Termination
    "UNKNOWN": "#6c757d",   # Unknown
}

tab1, tab2, tab3, tab4 = st.tabs(["📊 Overview", "💥 Crash List", "💾 Core Dumps", " OPTION MANUELLE GDB"])

# ───────────────────────────────────────────────────────────────────────────
#  TAB 1: OVERVIEW - MODIFICATION 3: Métriques par type de crash
# ───────────────────────────────────────────────────────────────────────────
with tab1:
    if df.empty:
        st.warning("⚠️ No crash data found.")
        with st.expander("How to generate crash data"):
            st.code("""
# 1. Configure coredumps
ulimit -c unlimited
sudo bash scripts/setup_coredump.sh ../crash_analyzer_project/coredumps_input

# 2. Run simulator
cd ../crash_simulator_project
./build/bin/crash_simulator --config scenario.cfg

# 3. Run analyzer
cd ../crash_analyzer_project
./input_analyzer --cores ./coredumps_input --output ./analyzer_output

# 4. Launch dashboard
streamlit run dashboard/app_dash.py
""")
    else:
        # MODIFICATION 3: Afficher le nombre de crashs par type
        st.subheader("📊 Nombre de Crashs par Type")
        
        crash_counts = df['crash_type'].value_counts()
        
        # Créer des colonnes dynamiques pour chaque type
        cols = st.columns(min(len(crash_counts), 4))
        
        for idx, (crash_type, count) in enumerate(crash_counts.items()):
            with cols[idx % 4]:
                st.markdown(f"""
                <div class="metric-card">
                    <div class="metric-value">{count}</div>
                    <div class="metric-label">{crash_type}</div>
                </div>
                """, unsafe_allow_html=True)
        
        st.divider()
        
        # MODIFICATION 2: Graphiques séparés
        col_chart1, col_chart2 = st.columns(2)
        
         
        with col_chart1:
            st.subheader("Crash Type Distribution")
            crash_counts = df['crash_type'].value_counts().head(10)
            
            # Créer une liste de couleurs fixes pour chaque type
            bar_colors = [FIXED_COLORS.get(ct, "#6c757d") for ct in crash_counts.index]
            
            fig = px.bar(
                x=crash_counts.values, 
                y=crash_counts.index,
                orientation='h',
                labels={'x': 'Nombre de Crashs', 'y': 'Type de Crash'},
                color=crash_counts.index,
                color_discrete_map={ct: FIXED_COLORS.get(ct, "#6c757d") for ct in crash_counts.index}
            )
            fig.update_layout(
                height=400, 
                showlegend=False,
                font=dict(color='black'),
                xaxis=dict(tickfont=dict(color='black', size=12)),
                yaxis=dict(tickfont=dict(color='black', size=12))
            )
            st.plotly_chart(fig, use_container_width=True)
        
     
        with col_chart2:
            st.subheader("Répartition par Signal")
            if 'fault_type' in df.columns:
                signal_counts = df['fault_type'].value_counts()
                
                # Mapper chaque signal à sa couleur (cohérente avec le bar chart)
                # SIGSEGV → Segmentation Fault → même couleur bleue
                signal_to_color = {}
                for sig in signal_counts.index:
                    # Trouver le type de crash correspondant au signal
                    crash_type = SIGNAL_TO_NAME.get(sig, "Unknown")
                    signal_to_color[sig] = FIXED_COLORS.get(crash_type, SIGNAL_COLOR_MAP.get(sig, "#6c757d"))
                
                fig = px.pie(
                    values=signal_counts.values,
                    names=signal_counts.index,
                    title="Répartition par Signal",
                    color=signal_counts.index,
                    color_discrete_map=signal_to_color,
                    hole=0.3  # Style donut (optionnel)
                )
                fig.update_layout(
                    height=400,
                    font=dict(color='black'),
                    legend=dict(font=dict(color='black', size=12))
                )
                fig.update_traces(textfont=dict(color='black', size=12))
                st.plotly_chart(fig, use_container_width=True)
            else:
                st.info("Données de signal non disponibles")
        
        if 'timestamp' in df.columns and df['timestamp'].notna().any():
            st.subheader("Crash Timeline")
            df_time = df.dropna(subset=['timestamp']).sort_values('timestamp')
            fig = px.line(
                df_time, x='timestamp', y='crash_type_code',
                title='Crashes Over Time', markers=True
            )
            fig.update_layout(
            height=300,
            xaxis=dict(tickfont=dict(color='black', size=11)),
            yaxis=dict(tickfont=dict(color='black', size=11)),
            font=dict(color='black')
        )
            st.plotly_chart(fig, use_container_width=True)

# ───────────────────────────────────────────────────────────────────────────
#  TAB 2: CRASH LIST - MODIFICATION 4: Suppression severity, fault_type → signal
# ───────────────────────────────────────────────────────────────────────────
with tab2:
    if df.empty:
        st.info("No crash data available")
    else:
        # Filtre sans severity
        col_f1 = st.columns(1)[0]
        with col_f1:
            crash_types = ['All'] + sorted(df['crash_type'].unique().tolist())
            filter_type = st.selectbox("Filter by Crash Type", crash_types)
        
        filtered = df.copy()
        if filter_type != 'All':
            filtered = filtered[filtered['crash_type'] == filter_type]
        
        st.caption(f"Showing {len(filtered)} of {len(df)} crashes")
        
        # Colonnes à afficher (sans severity, fault_type renommé en signal)
        display_cols = []
        if 'timestamp' in filtered.columns:
            display_cols.append('timestamp')
        if 'crash_type_code' in filtered.columns:
            display_cols.append('crash_type_code')
        if 'crash_type' in filtered.columns:
            display_cols.append('crash_type')
        if 'fault_type' in filtered.columns:
            # Renommer fault_type en signal pour l'affichage
            filtered = filtered.rename(columns={'fault_type': 'signal'})
            display_cols.append('signal')
        if 'file' in filtered.columns:
            display_cols.append('file')
        if 'line' in filtered.columns:
            display_cols.append('line')
        
        st.dataframe(filtered[display_cols], use_container_width=True)
        
        csv = filtered.to_csv(index=False)
        st.download_button("📥 Download CSV", csv, "analysis_report.csv", "text/csv")

# ───────────────────────────────────────────────────────────────────────────
#  TAB 3: CORE DUMPS - MODIFICATION 5: Suppression size_mb, nouveau graphique
# ───────────────────────────────────────────────────────────────────────────
with tab3:
    cores = list_core_files()
    if not cores:
        st.info(f"No core dump files found in `{CORE_DIR}`")
        st.code("""
ulimit -c unlimited
sudo bash scripts/setup_coredump.sh ../crash_analyzer_project/coredumps_input
../crash_simulator_project/build/bin/crash_simulator --config scenario.cfg
""")
    else:
        st.success(f"Found {len(cores)} core dump files in `{CORE_DIR}`")
        
        # Afficher sans size_mb
        cores_df = pd.DataFrame(cores)
        if 'size_mb' in cores_df.columns:
            cores_df = cores_df.drop(columns=['size_mb'])
        
        st.dataframe(cores_df, use_container_width=True)
        
        if len(cores) > 0:
            # MODIFICATION 5: Nouveau graphique avec la liste des crashs
            st.subheader("Liste des Core Dumps par Crash")
            
            # Extraire les informations des noms de fichiers core
            core_info = []
            for core in cores:
                filename = core['filename']
                # Essayer d'extraire le nom de l'exécutable du nom de fichier
                parts = filename.split('.')
                if len(parts) >= 2:
                    exe_name = parts[1] if len(parts) > 1 else filename
                else:
                    exe_name = filename
                
                core_info.append({
                    'Core File': filename,
                    'Executable': exe_name,
                    'Date': core['modified']
                })
            
            info_df = pd.DataFrame(core_info)
            
            fig = px.bar(
                info_df, 
                x='Core File', 
                y='Executable',
                title='Core Dumps par Executable',
                color='Executable',
                color_discrete_sequence=px.colors.sequential.Viridis
            )
            fig.update_layout(
            height=400, 
            xaxis_tickangle=-45,
            xaxis=dict(tickfont=dict(color='black', size=12)),
            yaxis=dict(tickfont=dict(color='black', size=12)),
            font=dict(color='black')
        )
            st.plotly_chart(fig, use_container_width=True)

# ───────────────────────────────────────────────────────────────────────────
#  TAB 4: OPTION MANUELLE GDB - MODIFICATION 6: Nouveau nom
# ───────────────────────────────────────────────────────────────────────────
with tab4:
    cores = list_core_files()
    if not cores:
        st.info("No core files available for analysis")
    else:
        col1, col2 = st.columns([2, 1])
        
        with col1:
            selected_core = st.selectbox("Select Core File", [c['filename'] for c in cores])
            core_path = next((c['path'] for c in cores if c['filename'] == selected_core), "")
        
        with col2:
            default_bin = find_binary() or ""
            binary_path = st.text_input(
                "Binary Path",
                value=default_bin,
                placeholder="/path/to/crash_simulator",
                help="Leave empty for auto-detection"
            )
            
            if default_bin:
                st.success(f"✅ Auto-detected: {default_bin}")
            else:
                st.warning("⚠️ No binary auto-detected. Specify path manually.")
        
        st.divider()
        
        if st.button("🔬 Run GDB Analysis", type="primary"):
            if core_path:
                with st.spinner("Analyzing core dump with GDB..."):
                    analysis = analyze_core_with_gdb(core_path, binary_path)
                    st.subheader("Backtrace & Registers")
                    st.code(analysis, language="text")
                    
                    if "SIGSEGV" in analysis:
                        st.error("⚠️ Signal: SIGSEGV (Segmentation Fault)")
                    elif "SIGABRT" in analysis:
                        st.error("⚠️ Signal: SIGABRT (Abort)")
                    elif "SIGFPE" in analysis:
                        st.warning("⚠️ Signal: SIGFPE (Floating Point Exception)")
                    elif "SIGILL" in analysis:
                        st.warning("⚠️ Signal: SIGILL (Illegal Instruction)")
                    
                    addr_match = re.search(r"0x[0-9a-f]+", analysis)
                    if addr_match:
                        st.info(f"💥 Crash Address: {addr_match.group()}")

# ═══════════════════════════════════════════════════════════════════════════
#  AUTO-REFRESH
# ═══════════════════════════════════════════════════════════════════════════
if auto_refresh:
    import time
    time.sleep(5)
    st.rerun()