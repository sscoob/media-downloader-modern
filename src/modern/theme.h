/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#ifndef MODERN_THEME_H
#define MODERN_THEME_H

#include "constants.h"

#include <QAbstractButton>
#include <QApplication>
#include <QBoxLayout>
#include <QColor>
#include <QFrame>
#include <QIcon>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QString>
#include <QTableWidget>
#include <QWidget>
#include <functional>

namespace Ui
{
	class MainWindow ;
}

namespace modern
{
	struct Tokens
	{
		bool dark ;
		QColor window ;     // page background
		QColor sidebar ;    // navigation background
		QColor surface ;    // cards
		QColor field ;      // inputs
		QColor hover ;
		QColor border ;
		QColor text ;
		QColor muted ;
		QColor disabled ;
		QColor accent ;
		QColor accentHover ;
		QColor accentText ; // text drawn on top of accent
		QColor success ;
		QColor danger ;
		QColor switchOff ;
		QColor switchKnob ;
	} ;

	const Tokens& tokens() ;

	// Derives tokens from the palette the theme engine set, then applies the stylesheet.
	void applyTheme( QApplication&,const QString& themeName,bool customized,const QString& toolTipStyleSheet ) ;

	// Re-tints icons, chrome, and theme listeners after applyTheme() runs at runtime.
	void refreshTheme( QWidget * window ) ;
	void applyWindowChrome( QWidget * window ) ;
	void onThemeChanged( QObject * owner,std::function< void() > callback ) ;

	// True while a modal scrim or full-page overlay is open on the window.
	bool hasActiveOverlay( QWidget * window ) ;

	// Register a cancel button so clicking the dimmed scrim outside a dialog also closes it.
	void setOverlayCancel( QWidget * dialog,QAbstractButton * button ) ;

	// Every icon is :/modern/<name>.svg drawn with currentColor and tinted at load time.
	QPixmap pixmap( const QString& name,const QColor&,int size ) ;
	QIcon icon( const QString& name,const QColor& color = QColor() ) ;

	// Button looks. Never style by objectName: the existing code changes it at runtime.
	enum class Role{ Primary,Secondary,Ghost,Icon,Danger } ;
	void setRole( QAbstractButton *,Role,const QString& iconName = QString() ) ;

	QLabel * heading( const QString&,QWidget * parent ) ;      // page title
	QLabel * caption( const QString&,QWidget * parent ) ;      // muted helper text
	QFrame * card( QWidget * parent ) ;                        // rounded surface, no layout set

	// Page layout with the standard page margins. Destroys nothing, page must have no layout yet.
	QVBoxLayout * pageLayout( QWidget * page ) ;

	void styleTable( QTableWidget *,int rowHeight = 0 ) ;

	// Plain wording for English users. A translated label is never touched.
	// Remembered and re-applied by retranslate().
	void relabel( QWidget *,const char * english,const QString& better ) ;
	void retranslate() ;

	// A dialog card centered over a page. It is shown and hidden together with "trigger"
	// (an existing widget the download code already shows and hides).
	// Returns the card: set a layout on it and move the dialog's widgets in.
	QFrame * overlay( QWidget * page,QWidget * trigger,int width = 520 ) ;

	// Same, but fills the whole page (used by full page sub views)
	QFrame * fullPageOverlay( QWidget * page,QWidget * trigger ) ;

	struct ShellActions
	{
		std::function< void() > openFolder ;
		std::function< int() > retryBatchFailed ;
		std::function< int() > clearBatchDone ;
		std::function< int() > retryPlaylistFailed ;
		std::function< int() > clearPlaylistDone ;
		std::function< void( const QString& ) > setTrayTooltip ;

		// v7.0.0 optional hooks
		std::function< void() > importBatchList ;
		std::function< void() > exportBatchList ;
		std::function< void() > exportPlaylistList ;
		std::function< void( int ) > retryBatchRow ;
		std::function< void( int ) > retryPlaylistRow ;
		std::function< void( int ) > openBatchRow ;
		std::function< void( int ) > openPlaylistRow ;
		std::function< void( int ) > revealBatchRow ;
		std::function< void( int ) > revealPlaylistRow ;
		std::function< void( int ) > removeBatchRow ;
		std::function< void( int ) > removePlaylistRow ;
		std::function< void( int ) > cancelBatchRow ;
		std::function< void( int ) > cancelPlaylistRow ;
		std::function< void() > batchDownloadSelected ;
		std::function< void() > playlistDownloadSelected ;
		std::function< void( int mode,bool ascending,bool foldersFirst ) > librarySetSort ;
		std::function< void( int& mode,bool& ascending,bool& foldersFirst ) > libraryGetSort ;
		std::function< void( const QString& ) > libraryNavigateTo ;
		std::function< QString() > libraryCurrentPath ;
		std::function< QString() > libraryRootPath ;
		std::function< qint64() > libraryTotalBytes ;
		std::function< QString() > basicLastFilePath ;
		std::function< void() > openConfigFolder ;
		std::function< QString() > dataPath ;
		std::function< bool() > saveHistoryEnabled ;
		std::function< void( bool ) > setSaveHistoryEnabled ;
	} ;

	// Thumbnails for the download lists
	QPixmap placeholder( const QString& icon,int width,int height,const QColor& ) ;
	QPixmap roundedThumbnail( const QPixmap& ) ;
	QPixmap coverThumbnail( const QPixmap&,int width,int height ) ; // fills, never stretches
}

#include "pages.h"

#endif
