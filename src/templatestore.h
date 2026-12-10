#pragma once

#include "preset.h"

#include <QList>
#include <QObject>
#include <QString>

namespace ArgPresets::Internal {

class TemplateSettings;

// Global templates. The settings object is not owned and must outlive this store.
class TemplateStore final : public QObject
{
    Q_OBJECT

public:
    explicit TemplateStore(TemplateSettings *settings, QObject *parent = nullptr);

    QList<ArgTemplate> templates() const { return m_templates; }
    ArgTemplate templateById(const QString &id) const;
    bool isNameTaken(const QString &name, const QString &exceptId = {}) const;
    QString add(const QString &name, const QString &pattern);
    bool update(const QString &id, const QString &name, const QString &pattern);
    bool remove(const QString &id);

    void load();
    void save();

signals:
    void changed();

private:
    TemplateSettings *m_settings = nullptr;
    QList<ArgTemplate> m_templates;
    // Raw TemplatesJson that failed to parse; backed up before the first save.
    QString m_corruptJson;
};

} // namespace ArgPresets::Internal
