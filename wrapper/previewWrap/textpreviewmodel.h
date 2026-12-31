#pragma once
#include "preview/textpreview.h"
#include "tasks/backgroundjob.h"

#include <QAbstractListModel>
#include <QtQml/qqmlregistration.h>
#include <memory>

// The rows of a text file for quick look (TextPreviewModel in QML). It holds the rows around the reader only:
// row 0 of the model is row `firstRow` of the file, which has `totalRows`.
class TextPreviewModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)      // empty lets go of the file
    Q_PROPERTY(double firstRow READ firstRow NOTIFY rowsChanged)
    Q_PROPERTY(double totalRows READ totalRows NOTIFY rowsChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)           // why there is nothing to show

public:
    explicit TextPreviewModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString path() const { return m_path; }
    void setPath(const QString& path);
    double firstRow() const { return static_cast<double>(m_window.first); }
    double totalRows() const { return static_cast<double>(m_total); }
    QString problem() const { return m_problem; }

    Q_INVOKABLE bool moveTo(double row);     // makes room round this row of the file; true if the rows of the model changed

signals:
    void pathChanged();
    void rowsChanged();
    void problemChanged();

private:
    void grow();
    void setProblem(const QString& problem);

    BackgroundJob m_job;
    std::shared_ptr<TextPreview> m_text;
    RowWindow m_window;
    std::uint64_t m_total = 0;
    QString m_path;
    QString m_problem;
};
