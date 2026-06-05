import psutil
import time
from rich.console import Console
from rich.table import Table
from rich.live import Live
from rich.panel import Panel

console = Console()

def get_metrics():
    # Collecte des données via psutil (plus fiable que le parsing de commandes bash)
    mem = psutil.virtual_memory()
    disk = psutil.disk_usage('/')
    net = psutil.net_io_counters(pernic=True).get('wlan0', psutil.net_io_counters())
    
    # Alertes
    alerts = []
    if psutil.cpu_percent() > 90: alerts.append("[bold red]ALERTE : CPU surchargé[/]")
    if mem.percent > 80: alerts.append("[bold red]ALERTE : RAM saturée[/]")
    
    return {
        "cpu_count": psutil.cpu_count(),
        "cpu_usage": psutil.cpu_percent(interval=None),
        "mem_total": mem.total // (1024**2),
        "mem_used": mem.used // (1024**2),
        "mem_pct": mem.percent,
        "disk_total": disk.total // (1024**3),
        "disk_pct": disk.percent,
        "ip": psutil.net_if_addrs().get('wlan0', [type('obj', (object,), {'address': 'N/A'})])[0].address,
        "alerts": alerts
    }

def generate_table():
    data = get_metrics()
    table = Table(title="Monitoring Système Linux", show_header=False, border_style="cyan")
    table.add_row("CPU", f"{data['cpu_usage']}% ({data['cpu_count']} coeurs)")
    table.add_row("Mémoire", f"{data['mem_used']}MB / {data['mem_total']}MB ({data['mem_pct']}%)")
    table.add_row("Disque", f"{data['disk_pct']}% utilisé sur {data['disk_total']}GB")
    table.add_row("Réseau IP", data['ip'])
    
    alert_text = "\n".join(data['alerts']) if data['alerts'] else "[green]Système stable[/]"
    return Panel(table, subtitle=alert_text, title="Dashboard")

# Affichage en temps réel
with Live(generate_table(), refresh_per_second=1) as live:
    while True:
        time.sleep(1)
        live.update(generate_table())
