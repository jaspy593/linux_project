#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTimer>
#include <QLabel>
#include <QProgressBar>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QFrame>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QGraphicsOpacityEffect>
#include <QStackedWidget>
#include <QPushButton>
#include <QVector>
#include <QDateTime>

// ── Circular gauge widget ──────────────────────────────────────────────
class CircularGauge : public QWidget {
    Q_OBJECT
    Q_PROPERTY(double value READ value WRITE setValue)
public:
    explicit CircularGauge(const QString &label,
                           const QColor  &color,
                           QWidget       *parent = nullptr);
    double  value() const { return m_value; }
    void    setValue(double v);
    void    setUnit(const QString &u) { m_unit = u; update(); }

protected:
    void paintEvent(QPaintEvent *) override;
    QSize sizeHint() const override { return {160, 160}; }

private:
    double  m_value = 0;
    QString m_label;
    QString m_unit  = "%";
    QColor  m_color;
};

// ── Spark-line history graph ───────────────────────────────────────────
class SparkLine : public QWidget {
    Q_OBJECT
public:
    explicit SparkLine(const QColor &color, QWidget *parent = nullptr);
    void addSample(double v);     // 0..100

protected:
    void paintEvent(QPaintEvent *) override;
    QSize sizeHint() const override { return {200, 50}; }

private:
    QVector<double> m_samples;
    QColor          m_color;
    static constexpr int MAX_SAMPLES = 60;
};

// ── Card frame helper ──────────────────────────────────────────────────
class CardWidget : public QFrame {
    Q_OBJECT
public:
    explicit CardWidget(QWidget *parent = nullptr);
};

// ── Main window ────────────────────────────────────────────────────────
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override = default;

protected:
    void paintEvent(QPaintEvent *) override;

private slots:
    void refreshData();

private:
    // ── UI builders ──
    QWidget* buildDashPage();
    QWidget* buildCpuPage();
    QWidget* buildMemPage();
    QWidget* buildDiskPage();
    QWidget* buildNetPage();
    QWidget* buildBatPage();
    QWidget* buildNavBar();

    void applyGlobalStyle();
    static QLabel* makeLabel(const QString &text, int ptSize,
                             bool bold = false,
                             const QString &color = "#FFFFFF");
    static QLabel* makeValueLabel(const QString &text = "—");
    static QFrame* makeSeparator();

    // ── Widgets shared between builder and refresher ──
    QStackedWidget *m_pages        = nullptr;

    // Dashboard gauges
    CircularGauge  *m_gaugeCpu     = nullptr;
    CircularGauge  *m_gaugeMem     = nullptr;
    CircularGauge  *m_gaugeDisk    = nullptr;
    CircularGauge  *m_gaugeTemp    = nullptr;

    // Spark lines
    SparkLine      *m_sparkCpu     = nullptr;
    SparkLine      *m_sparkMem     = nullptr;

    // CPU page
    QLabel *m_lblCpuUsed   = nullptr;
    QLabel *m_lblCpuFree   = nullptr;
    QLabel *m_lblCpuCores  = nullptr;
    QLabel *m_lblLoad1     = nullptr;
    QLabel *m_lblActProc   = nullptr;
    QLabel *m_lblUptime    = nullptr;
    SparkLine *m_sparkCpuBig = nullptr;

    // Memory page
    QLabel *m_lblMemTotal  = nullptr;
    QLabel *m_lblMemUsed   = nullptr;
    QLabel *m_lblMemFree   = nullptr;
    QLabel *m_lblMemCache  = nullptr;
    QLabel *m_lblSwapUsed  = nullptr;
    QProgressBar *m_pbMem  = nullptr;

    // Disk page
    QLabel *m_lblDiskTotal = nullptr;
    QLabel *m_lblDiskUsed  = nullptr;
    QLabel *m_lblDiskFree  = nullptr;
    QLabel *m_lblDiskPct   = nullptr;
    QProgressBar *m_pbDisk = nullptr;

    // Network page
    QLabel *m_lblIp        = nullptr;
    QLabel *m_lblRx        = nullptr;
    QLabel *m_lblTx        = nullptr;

    // Battery page
    QLabel *m_lblBatCap    = nullptr;
    QLabel *m_lblBatStat   = nullptr;
    CircularGauge *m_gaugeBat = nullptr;

    // Alert banner
    QLabel *m_alertBanner  = nullptr;

    QTimer *m_timer        = nullptr;
};

#endif // MAINWINDOW_H
