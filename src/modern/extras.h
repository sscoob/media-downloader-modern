/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#ifndef MODERN_EXTRAS_H
#define MODERN_EXTRAS_H

#include <QAbstractButton>
#include <QLineEdit>
#include <QList>
#include <QString>
#include <QTabWidget>
#include <QTableWidget>
#include <QWidget>
#include <QtGlobal>

#include <functional>

namespace modern
{
	// A short message that floats over the bottom of the window for a moment.
	void toast( const QString& text ) ;
	void toast( const QString& text,const QString& actionLabel,std::function< void() > action ) ;

	// Escape clicks "button" while "container" is on screen (and clicking outside a dialog scrim closes it).
	void closeOnEscape( QWidget * container,QAbstractButton * button ) ;

	// "3 of 8 done · 2 downloading" + contextual Retry failed / Clear done pills.
	QWidget * listSummaryBar( QTableWidget *,QWidget * parent,
				  const std::function< int() >& retryFailed,
				  const std::function< int() >& clearDone ) ;

	// Search box that hides the library rows that do not match.
	QLineEdit * tableFilter( QTableWidget *,int column,QWidget * parent ) ;

	// The basic downloader reports here, for the taskbar button.
	void reportBasicProgress( bool busy,double percent ) ;

	// Shortcuts, taskbar progress, mouse back/forward buttons. Call once, after the pages are built.
	void installExtras( QWidget * window,QTabWidget * pages,QTableWidget * batch,QTableWidget * playlist,
			    const QList< QLineEdit * >& links,const QList< QAbstractButton * >& adds,
			    const std::function< void( const QString& ) >& setTrayTooltip ) ;

	// v7.0.0 activity, history and command palette contracts.
	bool revealInExplorer( const QString& path ) ;
	int activeDownloadCount() ;

	struct HistoryEntry
	{
		QString title ;
		QString url ;
		QString filePath ;
		QString engine ;
		qint64 timestamp = 0 ;
		qint64 sizeBytes = 0 ;
	} ;

	void setHistoryConfig( std::function< QString() > dataPath,std::function< bool() > enabled ) ;
	void recordDownload( const HistoryEntry& entry ) ;
	void recordDownload( const QString& title,const QString& url,const QString& filePath,
			     const QString& engine = QString(),qint64 sizeBytes = 0 ) ;
	QList< HistoryEntry > recentDownloads( int limit = 3 ) ;
	void onHistoryChanged( QObject * owner,std::function< void() > callback ) ;
	void openHistoryDrawer( QWidget * host ) ;
	bool isHistoryDrawerOpen( QWidget * host ) ;
	void toggleShortcuts( QWidget * host ) ;

	struct PaletteCommand
	{
		QString id ;
		QString title ;
		QString category ;
		QString shortcut ;
		QString iconName ;
		std::function< void() > run ;
		std::function< bool() > enabled ;
	} ;

	void openCommandPalette( QWidget * host,const QList< PaletteCommand >& commands = {} ) ;
	bool isCommandPaletteOpen( QWidget * host ) ;
}

#endif
