#include "mainwindow.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QConicalGradient>
#include <QFont>
#include <QFontDatabase>
#include <QScrollArea>
#include <QScrollBar>
#include <QSizePolicy>
#include <QSpacerItem>
#include <QFile>
#include <QTextStream>
#include <QProcess>
#include <QDir>
#include <QNetworkInterface>
#include <QDebug>
#include <cmath>

//  Palette & geometry constants

static const QColor C_BG       { 10,  12,  20 };   // near-black background
static const QColor C_CARD     { 22,  26,  40 };   // card background
static const QColor C_CARD2    { 30,  35,  55 };   // card highlight row
static const QColor C_BORDER   { 45,  52,  80 };   // subtle border
static const QColor C_TEXT     {230, 235, 255 };   // primary text
static const QColor C_MUTED    {110, 120, 160 };   // muted text
static const QColor C_ACCENT   { 80, 160, 255 };   // blue accent
static const QColor C_GREEN    { 60, 220, 140 };   // green  (CPU)
static const QColor C_YELLOW   {255, 200,  60 };   // yellow (MEM)
static const QColor C_ORANGE   {255, 130,  50 };   // orange (DISK)
static const QColor C_RED      {255,  70,  80 };   // red    (TEMP / alert)
static const QColor C_TEAL     { 60, 200, 210 };   // teal   (NET)
static const QColor C_PURPLE   {160,  90, 255 };   // purple (BAT)

static constexpr int REFRESH_MS = 2000;

static QString readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromLocal8Bit(f.readAll()).trimmed();
}

static QStringList runCmd(const QString &cmd, const QStringList &args = {})
{
    QProcess p;
    p.start(cmd, args);
    p.waitForFinished(2000);
    return QString::fromLocal8Bit(p.readAllStandardOutput())
        .trimmed().split('\n', Qt::SkipEmptyParts);
}

struct SysData {
    // CPU
    int    cpuCores  = 0;
    double cpuUsed   = 0;   // %
    double load1     = 0;
    QString activeProc;
    QString uptime;
    // Memory  (MB)
    long memTotal = 0, memUsed = 0, memFree = 0, memCache = 0, swapUsed = 0;
    // Disk
    QString diskTotal, diskUsed, diskFree, diskPct;
    int diskPctInt = 0;
    // Temperature (°C)
    int temp = 0;
    // Battery
    int  batCap = -1;
    QString batStat;
    // Network
    QString ip;
    quint64 rxBytes = 0, txBytes = 0;
};

static SysData collectData()
{
    SysData d;

    // CPU coeur
    {
        auto lines = runCmd("nproc");
        if (!lines.isEmpty()) d.cpuCores = lines[0].trimmed().toInt();
    }

    // CPU utiliser via /proc/stat
    {
        static quint64 prevIdle = 0, prevTotal = 0;
        QFile f("/proc/stat");
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QString line = QString::fromLocal8Bit(f.readLine());
            QStringList tok = line.split(' ', Qt::SkipEmptyParts);
            if (tok.size() > 4) {
                quint64 user  = tok[1].toULongLong();
                quint64 nice  = tok[2].toULongLong();
                quint64 sys   = tok[3].toULongLong();
                quint64 idle  = tok[4].toULongLong();
                quint64 total = user + nice + sys + idle;
                quint64 dtot  = total - prevTotal;
                quint64 didl  = idle  - prevIdle;
                if (dtot > 0)
                    d.cpuUsed = 100.0 * (dtot - didl) / dtot;
                prevTotal = total; prevIdle = idle;
            }
        }
    }

    // Charge cpu
    {
        QStringList tok = readFile("/proc/loadavg").split(' ');
        if (tok.size() >= 4) {
            d.load1      = tok[0].toDouble();
            d.activeProc = tok[3];
        }
    }

    // Uptime 
    {
        auto lines = runCmd("uptime", {"-p"});
        if (!lines.isEmpty()) d.uptime = lines[0];
    }

    // Memoire 
    {
        QFile f("/proc/meminfo");
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            long buffers = 0;
            QTextStream ts(&f);
            QString line;
            while (ts.readLineInto(&line)) {
                QStringList tok = line.split(':');
                if (tok.size() < 2) continue;
                QString key = tok[0].trimmed();
                long val    = tok[1].trimmed().split(' ')[0].toLong(); // kB
                val /= 1024; // → MB
                if      (key == "MemTotal")   d.memTotal = val;
                else if (key == "MemFree")    d.memFree  = val;
                else if (key == "Buffers")    buffers    = val;
                else if (key == "Cached")     d.memCache = val;
                else if (key == "SwapFree")   d.swapUsed = val; // will subtract
                else if (key == "SwapTotal")  d.swapUsed = val - d.swapUsed;
            }
            d.memCache += buffers;
            d.memUsed   = d.memTotal - d.memFree - d.memCache;
        }
    }

    //  Disk 
    {
        auto lines = runCmd("df", {"-h", "/"});
        if (lines.size() >= 2) {
            QStringList tok = lines[1].split(QRegExp("\\s+"), Qt::SkipEmptyParts);
            if (tok.size() >= 6) {
                d.diskTotal = tok[1]; d.diskUsed  = tok[2];
                d.diskFree  = tok[3]; d.diskPct   = tok[4];
                d.diskPctInt = tok[4].replace('%','0').toInt();
            }
        }
    }

    // Temperature
    for (int z = 0; z < 8; ++z) {
        QString s = readFile(
            QString("/sys/class/thermal/thermal_zone%1/temp").arg(z));
        if (!s.isEmpty()) { d.temp = s.toInt() / 1000; break; }
    }

    // Battery 
    {
        QString cap  = readFile("/sys/class/power_supply/BAT0/capacity");
        QString stat = readFile("/sys/class/power_supply/BAT0/status");
        if (!cap.isEmpty())  d.batCap  = cap.toInt();
        if (!stat.isEmpty()) d.batStat = stat;
    }

    // Network 
    {
        d.ip = QHostAddress(QNetworkInterface::allAddresses()
                                .first()).toString();
        // adress ip 
        for (auto &addr : QNetworkInterface::allAddresses()) {
            if (!addr.isLoopback() &&
                addr.protocol() == QAbstractSocket::IPv4Protocol) {
                d.ip = addr.toString(); break;
            }
        }
        // bytes viens du wlan0 ou eth0
        for (const QString &iface : {"wlan0","eth0","enp0s3","ens33"}) {
            QString rx = readFile(
                QString("/sys/class/net/%1/statistics/rx_bytes").arg(iface));
            QString tx = readFile(
                QString("/sys/class/net/%1/statistics/tx_bytes").arg(iface));
            if (!rx.isEmpty()) {
                d.rxBytes = rx.toULongLong();
                d.txBytes = tx.toULongLong();
                break;
            }
        }
    }

    return d;
}

static QString humanBytes(quint64 b)
{
    if (b < 1024)       return QString("%1 B").arg(b);
    if (b < 1024*1024)  return QString("%1 KB").arg(b/1024);
    if (b < 1024LL*1024*1024) return QString("%1 MB").arg(b/(1024*1024));
    return QString("%1 GB").arg(b/(1024LL*1024*1024));
}

//  CircularGauge

CircularGauge::CircularGauge(const QString &label,
                             const QColor  &color,
                             QWidget       *parent)
    : QWidget(parent), m_label(label), m_color(color)
{
    setMinimumSize(130, 130);
}

void CircularGauge::setValue(double v)
{
    m_value = qBound(0.0, v, 100.0);
    update();
}

void CircularGauge::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    int  sz   = qMin(width(), height()) - 8;
    QRectF rc = QRectF((width()-sz)/2, (height()-sz)/2, sz, sz);

    // ── track ──
    QPen trackPen(C_CARD2, 8, Qt::SolidLine, Qt::FlatCap);
    p.setPen(trackPen);
    p.drawArc(rc.adjusted(4,4,-4,-4), 225*16, -270*16);

    // ── arc ──
    QConicalGradient cg(rc.center(), 225);
    cg.setColorAt(0.0, m_color.darker(130));
    cg.setColorAt(1.0, m_color);
    QPen arcPen(QBrush(cg), 8, Qt::SolidLine, Qt::RoundCap);
    p.setPen(arcPen);
    int span = -static_cast<int>(270.0 * m_value / 100.0) * 16;
    p.drawArc(rc.adjusted(4,4,-4,-4), 225*16, span);

    // ── glow ──
    QColor glow = m_color;
    glow.setAlpha(40);
    QPen glowPen(glow, 14, Qt::SolidLine, Qt::RoundCap);
    p.setPen(glowPen);
    p.drawArc(rc.adjusted(1,1,-1,-1), 225*16, span);

    // ── value text ──
    p.setPen(C_TEXT);
    QFont fv; fv.setPixelSize(sz/5); fv.setBold(true);
    p.setFont(fv);
    p.drawText(rc, Qt::AlignCenter,
               m_unit == "°C"
                   ? QString("%1°").arg(static_cast<int>(m_value))
                   : QString("%1%").arg(static_cast<int>(m_value)));

    // ── label ──
    p.setPen(C_MUTED);
    QFont fl; fl.setPixelSize(sz/9);
    p.setFont(fl);
    QRectF lr = rc.adjusted(0, sz*0.28, 0, 0);
    p.drawText(lr, Qt::AlignHCenter | Qt::AlignBottom, m_label);
}

//  effet

SparkLine::SparkLine(const QColor &color, QWidget *parent)
    : QWidget(parent), m_color(color)
{
    setMinimumHeight(50);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void SparkLine::addSample(double v)
{
    m_samples.append(qBound(0.0, v, 100.0));
    if (m_samples.size() > MAX_SAMPLES)
        m_samples.removeFirst();
    update();
}

void SparkLine::paintEvent(QPaintEvent *)
{
    if (m_samples.isEmpty()) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    int   W = width(), H = height();
    float dx = static_cast<float>(W) / (MAX_SAMPLES - 1);

    // ── filled area ──
    QPainterPath path;
    path.moveTo(0, H);
    for (int i = 0; i < m_samples.size(); ++i) {
        float x = i * dx;
        float y = H - static_cast<float>(m_samples[i]) / 100.0f * (H - 4);
        if (i == 0) path.lineTo(x, y);
        else        path.lineTo(x, y);
    }
    path.lineTo((m_samples.size()-1)*dx, H);
    path.closeSubpath();

    QLinearGradient grad(0,0,0,H);
    QColor top = m_color; top.setAlpha(90);
    QColor bot = m_color; bot.setAlpha(5);
    grad.setColorAt(0, top); grad.setColorAt(1, bot);
    p.fillPath(path, grad);

    // ── line ──
    QPainterPath line;
    for (int i = 0; i < m_samples.size(); ++i) {
        float x = i * dx;
        float y = H - static_cast<float>(m_samples[i]) / 100.0f * (H - 4);
        if (i == 0) line.moveTo(x, y);
        else        line.lineTo(x, y);
    }
    p.setPen(QPen(m_color, 1.8f));
    p.drawPath(line);
}

//  Cadre

CardWidget::CardWidget(QWidget *parent) : QFrame(parent)
{
    setFrameShape(QFrame::StyledPanel);
    setStyleSheet(QString(
                      "CardWidget {"
                      "  background:%1;"
                      "  border:1px solid %2;"
                      "  border-radius:14px;"
                      "}"
                      ).arg(C_CARD.name()).arg(C_BORDER.name()));
}

//  Static helpers

QLabel* MainWindow::makeLabel(const QString &text, int ptSize,
                              bool bold, const QString &color)
{
    auto *l = new QLabel(text);
    QFont f; f.setPointSize(ptSize); f.setBold(bold);
    l->setFont(f);
    l->setStyleSheet(QString("color:%1;background:transparent;").arg(color));
    return l;
}

QLabel* MainWindow::makeValueLabel(const QString &text)
{
    auto *l = new QLabel(text);
    QFont f; f.setPointSize(12); f.setBold(true);
    l->setFont(f);
    l->setStyleSheet(QString("color:%1;background:transparent;")
                         .arg(C_TEXT.name()));
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return l;
}

QFrame* MainWindow::makeSeparator()
{
    auto *f = new QFrame;
    f->setFrameShape(QFrame::HLine);
    f->setStyleSheet(
        QString("color:%1;background:%1;").arg(C_BORDER.name()));
    f->setFixedHeight(1);
    return f;
}

// Convenience: add a key/value row inside a card layout 

static void addRow(QVBoxLayout *vl,
                   const QString &key, QLabel *&valLabel,
                   const QColor &accent = QColor(230,235,255),
                   bool separator = true)
{
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0,0,0,0);

    auto *kl = new QLabel(key);
    QFont kf; kf.setPointSize(10);
    kl->setFont(kf);
    kl->setStyleSheet(
        QString("color:%1;background:transparent;").arg(C_MUTED.name()));

    valLabel = new QLabel("—");
    QFont vf; vf.setPointSize(10); vf.setBold(true);
    valLabel->setFont(vf);
    valLabel->setStyleSheet(
        QString("color:%1;background:transparent;").arg(accent.name()));
    valLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    row->addWidget(kl, 1);
    row->addWidget(valLabel, 1);
    vl->addLayout(row);
    if (separator) vl->addWidget([]{
            auto *f=new QFrame;
            f->setFrameShape(QFrame::HLine);
            f->setStyleSheet(QString("background:%1;").arg(C_BORDER.name()));
            f->setFixedHeight(1);
            return f;
        }());
}

//  Style global

void MainWindow::applyGlobalStyle()
{
    qApp->setStyleSheet(QString(R"(
        QMainWindow, QWidget {
            background: %1;
            color: %2;
            font-family: "Segoe UI", "SF Pro Display", "Helvetica Neue", sans-serif;
        }
        QScrollArea { border: none; background: transparent; }
        QScrollBar:vertical {
            background: %3; width: 4px; border-radius: 2px;
        }
        QScrollBar::handle:vertical {
            background: %4; border-radius: 2px; min-height: 20px;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height:0; }
        QProgressBar {
            background: %3; border: none; border-radius: 5px; height: 8px;
        }
        QProgressBar::chunk { border-radius: 5px; }
    )").arg(C_BG.name())
                            .arg(C_TEXT.name())
                            .arg(C_CARD2.name())
                            .arg(C_ACCENT.name()));
}

//  Nav bar

QWidget* MainWindow::buildNavBar()
{
    struct Tab { QString icon; QString label; };
    static const Tab tabs[] = {
        {"⬡","Tableau"},{"⚙","CPU"},{"▣","RAM"},
        {"◉","Disk"},   {"⇄","Net"},{"⚡","Bat"}
    };
    static const QColor colors[] = {
        C_ACCENT, C_GREEN, C_YELLOW, C_ORANGE, C_TEAL, C_PURPLE
    };

    auto *bar  = new QWidget;
    bar->setFixedHeight(60);
    bar->setStyleSheet(
        QString("background:%1;border-top:1px solid %2;")
            .arg(C_CARD.name()).arg(C_BORDER.name()));

    auto *hl = new QHBoxLayout(bar);
    hl->setContentsMargins(0, 0, 0, 0);
    hl->setSpacing(0);

    for (int i = 0; i < 6; ++i) {
        auto *btn = new QPushButton(
            QString("%1\n%2").arg(tabs[i].icon).arg(tabs[i].label));
        btn->setCheckable(true);
        if (i == 0) btn->setChecked(true);

        const QColor c = colors[i];
        btn->setStyleSheet(QString(R"(
            QPushButton {
                background:transparent; border:none;
                color:%1; font-size:9pt; padding:4px 2px;
            }
            QPushButton:checked {
                color:%2;
                border-top: 2px solid %2;
                font-weight:bold;
            }
            QPushButton:hover { background:%3; }
        )").arg(C_MUTED.name()).arg(c.name()).arg(C_CARD2.name()));

        int idx = i;
        connect(btn, &QPushButton::clicked, this, [this, btn, idx, bar](){
            m_pages->setCurrentIndex(idx);
            // uncheck siblings
            for (auto *child : bar->findChildren<QPushButton*>())
                child->setChecked(child == btn);
        });

        hl->addWidget(btn, 1);
    }
    return bar;
}

//  page tableau de bord

QWidget* MainWindow::buildDashPage()
{
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *page = new QWidget;
    auto *vl   = new QVBoxLayout(page);
    vl->setContentsMargins(16, 16, 16, 16);
    vl->setSpacing(14);

    // ── title ──
    auto *titleRow = new QHBoxLayout;
    auto *title = makeLabel("Système", 18, true, C_TEXT.name());
    auto *sub   = makeLabel("Moniteur", 10, false, C_MUTED.name());
    titleRow->addWidget(title);
    titleRow->addStretch();
    titleRow->addWidget(sub);
    vl->addLayout(titleRow);

    // ── alert banner ──
    m_alertBanner = new QLabel("✔  Tout normal");
    m_alertBanner->setStyleSheet(
        QString("background:%1;color:%2;border-radius:8px;"
                "padding:6px 12px;font-size:10pt;")
            .arg(C_GREEN.darker(200).name()).arg(C_GREEN.name()));
    m_alertBanner->setAlignment(Qt::AlignCenter);
    vl->addWidget(m_alertBanner);

    // ── 4 gauges ──
    auto *gaugeCard = new CardWidget;
    auto *gl = new QGridLayout(gaugeCard);
    gl->setContentsMargins(12,12,12,12);
    gl->setSpacing(8);

    m_gaugeCpu  = new CircularGauge("CPU",  C_GREEN);
    m_gaugeMem  = new CircularGauge("RAM",  C_YELLOW);
    m_gaugeDisk = new CircularGauge("Disk", C_ORANGE);
    m_gaugeTemp = new CircularGauge("Temp", C_RED);
    m_gaugeTemp->setUnit("°C");

    gl->addWidget(m_gaugeCpu,  0, 0);
    gl->addWidget(m_gaugeMem,  0, 1);
    gl->addWidget(m_gaugeDisk, 1, 0);
    gl->addWidget(m_gaugeTemp, 1, 1);
    vl->addWidget(gaugeCard);

    // ── spark lines card ──
    auto *sparkCard = new CardWidget;
    auto *sl = new QVBoxLayout(sparkCard);
    sl->setContentsMargins(12,12,12,12);
    sl->setSpacing(6);

    sl->addWidget(makeLabel("Historique CPU", 9, false, C_MUTED.name()));
    m_sparkCpu = new SparkLine(C_GREEN);
    sl->addWidget(m_sparkCpu);

    sl->addWidget(makeSeparator());

    sl->addWidget(makeLabel("Historique RAM", 9, false, C_MUTED.name()));
    m_sparkMem = new SparkLine(C_YELLOW);
    sl->addWidget(m_sparkMem);

    vl->addWidget(sparkCard);
    vl->addStretch();

    scroll->setWidget(page);
    return scroll;
}

//  page CPU

QWidget* MainWindow::buildCpuPage()
{
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *page = new QWidget;
    auto *vl   = new QVBoxLayout(page);
    vl->setContentsMargins(16,16,16,16);
    vl->setSpacing(14);

    vl->addWidget(makeLabel("Processeur", 18, true, C_TEXT.name()));

    // ── big spark ──
    auto *sparkCard = new CardWidget;
    auto *sl = new QVBoxLayout(sparkCard);
    sl->setContentsMargins(12,12,12,12);
    sl->setSpacing(4);
    sl->addWidget(makeLabel("Utilisation CPU (60 s)", 9, false, C_MUTED.name()));
    m_sparkCpuBig = new SparkLine(C_GREEN);
    m_sparkCpuBig->setMinimumHeight(80);
    sl->addWidget(m_sparkCpuBig);
    vl->addWidget(sparkCard);

    // ── details card ──
    auto *detCard = new CardWidget;
    auto *dl = new QVBoxLayout(detCard);
    dl->setContentsMargins(16,14,16,14);
    dl->setSpacing(8);

    addRow(dl, "Utilisation",  m_lblCpuUsed,  C_GREEN);
    addRow(dl, "Libre",        m_lblCpuFree,  C_MUTED);
    addRow(dl, "Cœurs",        m_lblCpuCores, C_ACCENT);
    addRow(dl, "Charge moy. 1 min", m_lblLoad1, C_YELLOW);
    addRow(dl, "Processus actifs",  m_lblActProc, C_TEAL);
    addRow(dl, "Uptime",       m_lblUptime,   C_MUTED, false);

    vl->addWidget(detCard);
    vl->addStretch();

    scroll->setWidget(page);
    return scroll;
}

//  Memoire 

QWidget* MainWindow::buildMemPage()
{
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *page = new QWidget;
    auto *vl   = new QVBoxLayout(page);
    vl->setContentsMargins(16,16,16,16);
    vl->setSpacing(14);

    vl->addWidget(makeLabel("Mémoire", 18, true, C_TEXT.name()));

    // ── progress ──
    auto *pbCard = new CardWidget;
    auto *pl = new QVBoxLayout(pbCard);
    pl->setContentsMargins(16,14,16,14);
    pl->setSpacing(8);
    pl->addWidget(makeLabel("Utilisation RAM", 9, false, C_MUTED.name()));
    m_pbMem = new QProgressBar;
    m_pbMem->setRange(0, 100);
    m_pbMem->setTextVisible(false);
    m_pbMem->setFixedHeight(10);
    m_pbMem->setStyleSheet(
        QString("QProgressBar{background:%1;border:none;border-radius:5px;}"
                "QProgressBar::chunk{background:%2;border-radius:5px;}")
            .arg(C_CARD2.name()).arg(C_YELLOW.name()));
    pl->addWidget(m_pbMem);
    vl->addWidget(pbCard);

    // ── details card ──
    auto *detCard = new CardWidget;
    auto *dl = new QVBoxLayout(detCard);
    dl->setContentsMargins(16,14,16,14);
    dl->setSpacing(8);

    addRow(dl, "Total",          m_lblMemTotal, C_ACCENT);
    addRow(dl, "Utilisée",       m_lblMemUsed,  C_YELLOW);
    addRow(dl, "Libre",          m_lblMemFree,  C_GREEN);
    addRow(dl, "Cache / Buffer", m_lblMemCache, C_TEAL);
    addRow(dl, "Échange (swap)", m_lblSwapUsed, C_ORANGE, false);

    vl->addWidget(detCard);
    vl->addStretch();

    scroll->setWidget(page);
    return scroll;
}

//   page Disk

QWidget* MainWindow::buildDiskPage()
{
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *page = new QWidget;
    auto *vl   = new QVBoxLayout(page);
    vl->setContentsMargins(16,16,16,16);
    vl->setSpacing(14);

    vl->addWidget(makeLabel("Stockage", 18, true, C_TEXT.name()));

    auto *pbCard = new CardWidget;
    auto *pl = new QVBoxLayout(pbCard);
    pl->setContentsMargins(16,14,16,14);
    pl->setSpacing(8);
    pl->addWidget(makeLabel("Partition racine  /", 9, false, C_MUTED.name()));
    m_pbDisk = new QProgressBar;
    m_pbDisk->setRange(0, 100);
    m_pbDisk->setTextVisible(false);
    m_pbDisk->setFixedHeight(10);
    m_pbDisk->setStyleSheet(
        QString("QProgressBar{background:%1;border:none;border-radius:5px;}"
                "QProgressBar::chunk{background:%2;border-radius:5px;}")
            .arg(C_CARD2.name()).arg(C_ORANGE.name()));
    pl->addWidget(m_pbDisk);
    vl->addWidget(pbCard);

    auto *detCard = new CardWidget;
    auto *dl = new QVBoxLayout(detCard);
    dl->setContentsMargins(16,14,16,14);
    dl->setSpacing(8);

    addRow(dl, "Total",    m_lblDiskTotal, C_ACCENT);
    addRow(dl, "Utilisé",  m_lblDiskUsed,  C_ORANGE);
    addRow(dl, "Libre",    m_lblDiskFree,  C_GREEN);
    addRow(dl, "Pourcentage", m_lblDiskPct, C_YELLOW, false);

    vl->addWidget(detCard);
    vl->addStretch();

    scroll->setWidget(page);
    return scroll;
}


//  page reseaux

QWidget* MainWindow::buildNetPage()
{
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *page = new QWidget;
    auto *vl   = new QVBoxLayout(page);
    vl->setContentsMargins(16,16,16,16);
    vl->setSpacing(14);

    vl->addWidget(makeLabel("Réseau", 18, true, C_TEXT.name()));

    auto *detCard = new CardWidget;
    auto *dl = new QVBoxLayout(detCard);
    dl->setContentsMargins(16,14,16,14);
    dl->setSpacing(8);

    addRow(dl, "Adresse IP",    m_lblIp, C_ACCENT);
    addRow(dl, "Débit reçu",    m_lblRx, C_GREEN);
    addRow(dl, "Débit envoyé",  m_lblTx, C_TEAL, false);

    vl->addWidget(detCard);
    vl->addStretch();

    scroll->setWidget(page);
    return scroll;
}


//  page Battery 

QWidget* MainWindow::buildBatPage()
{
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *page = new QWidget;
    auto *vl   = new QVBoxLayout(page);
    vl->setContentsMargins(16,16,16,16);
    vl->setSpacing(14);

    vl->addWidget(makeLabel("Batterie", 18, true, C_TEXT.name()));

    auto *gaugeCard = new CardWidget;
    auto *gl = new QHBoxLayout(gaugeCard);
    gl->setContentsMargins(16,16,16,16);
    m_gaugeBat = new CircularGauge("Batterie", C_PURPLE);
    m_gaugeBat->setMinimumSize(180,180);
    gl->addStretch();
    gl->addWidget(m_gaugeBat);
    gl->addStretch();
    vl->addWidget(gaugeCard);

    auto *detCard = new CardWidget;
    auto *dl = new QVBoxLayout(detCard);
    dl->setContentsMargins(16,14,16,14);
    dl->setSpacing(8);

    addRow(dl, "Charge",  m_lblBatCap,  C_PURPLE);
    addRow(dl, "État",    m_lblBatStat, C_TEAL, false);

    vl->addWidget(detCard);
    vl->addStretch();

    scroll->setWidget(page);
    return scroll;
}


//  MainWindow constructeur

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle("System Monitor");
    setMinimumSize(380, 680);
    resize(420, 750);

    applyGlobalStyle();

    // ── central widget ──
    auto *central = new QWidget(this);
    setCentralWidget(central);

    auto *rootVl = new QVBoxLayout(central);
    rootVl->setContentsMargins(0,0,0,0);
    rootVl->setSpacing(0);

    // ── status bar (top) ──
    auto *statusBar = new QWidget;
    statusBar->setFixedHeight(30);
    statusBar->setStyleSheet(
        QString("background:%1;").arg(C_CARD.name()));
    auto *sbhl = new QHBoxLayout(statusBar);
    sbhl->setContentsMargins(12,0,12,0);
    auto *lbTime = new QLabel;
    lbTime->setStyleSheet(
        QString("color:%1;font-size:9pt;background:transparent;")
            .arg(C_MUTED.name()));
    auto *lbApp = makeLabel("⬡  SysMon", 9, true, C_ACCENT.name());
    lbApp->setStyleSheet(
        QString("color:%1;font-size:9pt;background:transparent;")
            .arg(C_ACCENT.name()));
    sbhl->addWidget(lbApp);
    sbhl->addStretch();
    sbhl->addWidget(lbTime);
    // temps reel avec timer
    connect(new QTimer(this), &QTimer::timeout, [lbTime](){
        lbTime->setText(QDateTime::currentDateTime().toString("hh:mm"));
    });
    qobject_cast<QTimer*>(sender()); // dummy
    {
        auto *t = new QTimer(this);
        t->setInterval(1000);
        t->start();
        connect(t, &QTimer::timeout, [lbTime](){
            lbTime->setText(QDateTime::currentDateTime().toString("hh:mm"));
        });
    }
    rootVl->addWidget(statusBar);

    // ── pages ──
    m_pages = new QStackedWidget;
    m_pages->addWidget(buildDashPage());
    m_pages->addWidget(buildCpuPage());
    m_pages->addWidget(buildMemPage());
    m_pages->addWidget(buildDiskPage());
    m_pages->addWidget(buildNetPage());
    m_pages->addWidget(buildBatPage());
    rootVl->addWidget(m_pages, 1);

    // ── nav bar (bottom) ──
    rootVl->addWidget(buildNavBar());

    // ── refresh timer ──
    m_timer = new QTimer(this);
    m_timer->setInterval(REFRESH_MS);
    connect(m_timer, &QTimer::timeout, this, &MainWindow::refreshData);
    m_timer->start();
    refreshData(); // immediate first refresh
}

//  paintEvent – subtle gradient background

void MainWindow::paintEvent(QPaintEvent *e)
{
    QMainWindow::paintEvent(e);
    QPainter p(this);
    QLinearGradient g(0,0,0,height());
    g.setColorAt(0, QColor(15, 18, 35));
    g.setColorAt(1, QColor( 8, 10, 18));
    p.fillRect(rect(), g);
}

//  reposition cadre

void MainWindow::refreshData()
{
    SysData d = collectData();

    // ── Dashboard gauges ──
    m_gaugeCpu ->setValue(d.cpuUsed);
    m_gaugeMem ->setValue(d.memTotal > 0
                             ? 100.0 * d.memUsed / d.memTotal : 0);
    m_gaugeDisk->setValue(d.diskPctInt);
    m_gaugeTemp->setValue(d.temp);

    // ── Spark lines ──
    m_sparkCpu   ->addSample(d.cpuUsed);
    m_sparkMem   ->addSample(d.memTotal > 0
                              ? 100.0 * d.memUsed / d.memTotal : 0);
    m_sparkCpuBig->addSample(d.cpuUsed);

    // ── CPU page ──
    m_lblCpuUsed ->setText(QString("%1 %").arg(d.cpuUsed,  0,'f',1));
    m_lblCpuFree ->setText(QString("%1 %").arg(100.0-d.cpuUsed, 0,'f',1));
    m_lblCpuCores->setText(QString::number(d.cpuCores));
    m_lblLoad1   ->setText(QString::number(d.load1, 'f', 2));
    m_lblActProc ->setText(d.activeProc);
    m_lblUptime  ->setText(d.uptime.isEmpty() ? "n/a" : d.uptime);

    // ── Memory page ──
    int memPct = d.memTotal > 0
                     ? static_cast<int>(100.0 * d.memUsed / d.memTotal) : 0;
    m_pbMem->setValue(memPct);
    m_lblMemTotal->setText(QString("%1 MB").arg(d.memTotal));
    m_lblMemUsed ->setText(QString("%1 MB (%2%)").arg(d.memUsed).arg(memPct));
    m_lblMemFree ->setText(QString("%1 MB").arg(d.memFree));
    m_lblMemCache->setText(QString("%1 MB").arg(d.memCache));
    m_lblSwapUsed->setText(QString("%1 MB").arg(d.swapUsed));

    // ── Disk page ──
    m_pbDisk->setValue(d.diskPctInt);
    m_lblDiskTotal->setText(d.diskTotal);
    m_lblDiskUsed ->setText(d.diskUsed);
    m_lblDiskFree ->setText(d.diskFree);
    m_lblDiskPct  ->setText(d.diskPct);

    // ── Network page ──
    m_lblIp->setText(d.ip.isEmpty() ? "n/a" : d.ip);
    m_lblRx->setText(humanBytes(d.rxBytes));
    m_lblTx->setText(humanBytes(d.txBytes));

    // ── Battery page ──
    if (d.batCap >= 0) {
        m_gaugeBat->setValue(d.batCap);
        m_lblBatCap ->setText(QString("%1 %").arg(d.batCap));
        m_lblBatStat->setText(d.batStat);
    } else {
        m_gaugeBat->setValue(0);
        m_lblBatCap ->setText("N/A");
        m_lblBatStat->setText("Secteur");
    }

    // ── Alerts ──
    QStringList alerts;
    if (d.cpuUsed    > 90) alerts << "⚠ CPU surchargé";
    if (memPct       > 80) alerts << "⚠ RAM presque saturée";
    if (d.diskPctInt > 80) alerts << "⚠ Disque saturé";
    if (d.temp       > 80) alerts << "⚠ Température critique";
    if (d.batCap >= 0 && d.batCap < 20 && d.batStat != "Charging")
        alerts << "⚠ Batterie faible";

    if (alerts.isEmpty()) {
        m_alertBanner->setText("✔  Tout normal");
        m_alertBanner->setStyleSheet(
            QString("background:%1;color:%2;border-radius:8px;"
                    "padding:6px 12px;font-size:10pt;")
                .arg(C_GREEN.darker(220).name()).arg(C_GREEN.name()));
    } else {
        m_alertBanner->setText(alerts.join("   "));
        m_alertBanner->setStyleSheet(
            QString("background:%1;color:%2;border-radius:8px;"
                    "padding:6px 12px;font-size:10pt;font-weight:bold;")
                .arg(C_RED.darker(230).name()).arg(C_RED.name()));
    }
}
