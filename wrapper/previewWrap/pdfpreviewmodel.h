#pragma once
#include "tasks/backgroundjob.h"

#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

// The page sizes of a PDF for quick look (PdfPreviewModel in QML). The pages come from PreviewImageProvider.
class PdfPreviewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)      // empty lets go of the file
    Q_PROPERTY(QVariantList pages READ pages NOTIFY pagesChanged)            // [{width, height}]
    Q_PROPERTY(QString problem READ problem NOTIFY pagesChanged)             // why there is nothing to show

public:
    explicit PdfPreviewModel(QObject* parent = nullptr);

    QString path() const { return m_path; }
    void setPath(const QString& path);
    QVariantList pages() const { return m_pages; }
    QString problem() const { return m_problem; }

signals:
    void pathChanged();
    void pagesChanged();

private:
    void show(const QVariantList& pages, const QString& problem);

    BackgroundJob m_job;
    QVariantList m_pages;
    QString m_path;
    QString m_problem;
};
