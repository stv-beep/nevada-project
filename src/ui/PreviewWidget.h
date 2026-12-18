#pragma once
#include <QWidget>
#include <QImage>

class PreviewWidget : public QWidget {
    Q_OBJECT
public:
    explicit PreviewWidget(QWidget* parent = nullptr);
    void setFrame(const QImage& img);
    void setInfo(const QString& project, const QString& preview);
    void setProjectAspect(double a) { m_aspect = a; update(); }
    int takePaintedFrames(){int n=painted;painted=0;return n;}
    QSize sizeHint() const override { return QSize(640, 400); }

signals:
    void resized();

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;

public:
    QRect videoRect() const;

private:
    int painted=0;
    bool fresh=false;
    QImage m_frame;
    QString m_projInfo, m_prevInfo;
    double m_aspect = 16.0 / 9.0;
};
