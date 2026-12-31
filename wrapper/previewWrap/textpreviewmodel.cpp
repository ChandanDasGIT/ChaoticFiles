#include "textpreviewmodel.h"

TextPreviewModel::TextPreviewModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

int TextPreviewModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_window.count);
}

QVariant TextPreviewModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || role != Qt::DisplayRole || !m_text) return {};
    return QString::fromStdString(m_text->row(m_window.first + static_cast<std::uint64_t>(index.row())));
}

QHash<int, QByteArray> TextPreviewModel::roleNames() const
{
    return {{Qt::DisplayRole, "line"}};
}

void TextPreviewModel::setPath(const QString& path)
{
    if (path == m_path) return;
    m_job.cancel();
    beginResetModel();
    m_path = path;
    m_text.reset();
    m_window = {};
    m_total = 0;
    endResetModel();
    setProblem({});
    emit pathChanged();
    emit rowsChanged();
    if (path.isEmpty()) return;

    m_text = std::make_shared<TextPreview>();
    m_job.start([this, text = m_text, file = path.toStdString()](const BackgroundJob::Handle& handle) {
        const auto tell = [&](const QString& problem) {
            handle.post([this, text, problem] {
                QMetaObject::invokeMethod(this, [this, text, problem] {
                    if (text != m_text) return;      // another file by now
                    grow();
                    setProblem(problem);
                }, Qt::QueuedConnection);
            });
        };
        const Outcome outcome = text->scan(file, [&handle] { return handle.cancelled(); }, [&tell] { tell({}); });
        tell(QString::fromStdString(outcome.error));
    });
}

bool TextPreviewModel::moveTo(double row)
{
    const RowWindow window = TextPreview::windowFor(m_window, static_cast<std::uint64_t>(row), m_total);
    if (window == m_window) return false;
    beginResetModel();
    m_window = window;
    endResetModel();
    emit rowsChanged();
    return true;
}

void TextPreviewModel::grow()
{
    m_total = m_text->rowCount();
    const RowWindow window = TextPreview::extended(m_window, m_total);
    if (window.count > m_window.count) {
        beginInsertRows({}, static_cast<int>(m_window.count), static_cast<int>(window.count) - 1);
        m_window = window;
        endInsertRows();
    }
    emit rowsChanged();
}

void TextPreviewModel::setProblem(const QString& problem)
{
    if (problem == m_problem) return;
    m_problem = problem;
    emit problemChanged();
}
