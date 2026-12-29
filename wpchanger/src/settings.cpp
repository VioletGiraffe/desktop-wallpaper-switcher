#include "settings.h"

#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QSettings>
#include <QStringList>
RESTORE_COMPILER_WARNINGS

void moveSettingsFromOldAppName()
{
	QSettings settings;
	QSettings oldSettings(settings.format(), settings.scope(), settings.organizationName(), "WPChanger");
	// The fallbacks are settings of the whole organization or computer, not of one application
	settings.setFallbacksEnabled(false);
	oldSettings.setFallbacksEnabled(false);

	if (!settings.allKeys().isEmpty())
		return;

	for (const QString& key : oldSettings.allKeys())
		settings.setValue(key, oldSettings.value(key));

	// A copy left here would come back if the user deletes the current settings
	oldSettings.clear();
}
