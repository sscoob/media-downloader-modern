/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#ifndef MODERN_THEME_H
#define MODERN_THEME_H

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
		QColor accent ;
		QColor accentHover ;
		QColor accentText ; // text drawn on top of accent
		QColor success ;
		QColor danger ;
	} ;

	const Tokens& tokens() ;

	// Derives tokens from the palette the theme engine set, then applies the stylesheet.
	void applyTheme( QApplication&,const QString& themeName,bool customized,const QString& toolTipStyleSheet ) ;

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

	// Per page builders. They only move existing widgets into layouts.
	void buildDownloadPage( Ui::MainWindow&,const std::function< void() >& openFolder ) ;
	void buildBatchPage( Ui::MainWindow& ) ;
	void buildPlaylistPage( Ui::MainWindow& ) ;
	void buildLibraryPage( Ui::MainWindow& ) ;
	void buildSettingsPage( Ui::MainWindow& ) ;
	void buildAboutPage( Ui::MainWindow& ) ;

	// Sidebar, page header and window chrome. Calls all builders above.
	void buildShell( QWidget * window,Ui::MainWindow&,const std::function< void() >& openFolder ) ;

	// Call after Ui::MainWindow::retranslateUi
	void retranslateShell() ;

	// Row state for the download lists, set by tableWidget
	enum { StateRole = Qt::UserRole + 101,TitleRole } ;

	// Thumbnails for the download lists
	QPixmap placeholder( const QString& icon,int width,int height,const QColor& ) ;
	QPixmap roundedThumbnail( const QPixmap& ) ;
	QPixmap coverThumbnail( const QPixmap&,int width,int height ) ; // fills, never stretches
}

#endif
