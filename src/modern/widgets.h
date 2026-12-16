/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#ifndef MODERN_WIDGETS_H
#define MODERN_WIDGETS_H

#include <QComboBox>
#include <QLineEdit>
#include <QObject>
#include <QEvent>
#include <QFrame>
#include <QList>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>
#include <QWidget>

#include <functional>

namespace modern
{
	// Runs a function when one of the given events reaches the widget.
	class Watch : public QObject
	{
	public:
		using Function = std::function< void() > ;
		Watch( QWidget * w,QList< QEvent::Type > events,Function f ) :
			QObject( w ),m_events( std::move( events ) ),m_function( std::move( f ) )
		{
			w->installEventFilter( this ) ;
		}
		bool eventFilter( QObject *,QEvent * e ) override
		{
			if( m_events.contains( e->type() ) ){

				m_function() ;
			}

			return false ;
		}
	private:
		QList< QEvent::Type > m_events ;
		Function m_function ;
	} ;

	// Runs a function once after a burst of changes
	std::function< void() > later( QObject * parent,int ms,std::function< void() > f ) ;

	// Connects dataChanged, rowsInserted, rowsRemoved, and modelReset on a table
	void onTableChange( QTableWidget * t,QObject * owner,const std::function< void() >& f ) ;

	// "target" is visible only while the download code keeps "source" visible.
	void showTogether( QWidget * source,QWidget * target ) ;

	// A button that is only on screen while it can be used, like Cancel.
	void hideWhenDisabled( QPushButton * ) ;

	// Big rounded url input holding the url line edit, its side buttons and the main action.
	QFrame * urlField( QWidget * parent,QLineEdit *,const QString& placeholder,const QList< QWidget * >& trailing,
			   const std::function< void( const QString& ) >& openInPlaylist = {} ) ;

	// Auto, Best, 1080p, 720p, MP3 + the existing full preset menu and an Advanced toggle.
	// "advanced" is the collapsible area, hidden to start with.
	QWidget * formatBar( QWidget * parent,QLineEdit * options,QComboBox * engine,QPushButton * menu,QWidget * advanced ) ;

	// Label on the left, the given widgets on the right.
	QWidget * formRow( QWidget * parent,QWidget * label,const QList< QWidget * >& widgets ) ;

	// Centered icon + text shown over an empty table
	void emptyState( QTableWidget *,const QString& icon,const QString& title,const QString& text ) ;
	void refreshEmptyState( QTableWidget * ) ;

	// Card style rows for the batch and playlist tables
	void installRowDelegate( QTableWidget * ) ;

	// One line rows for every other table. "leading" lines up the second column instead of centering it.
	void installPlainRows( QTableWidget *,bool leading = false ) ;

	// The last "12.5%" in a progress line, below zero when there is none
	double progressIn( const QString& ) ;

	// The text as a web link, or empty when it is not one
	QString webLink( const QString& ) ;

	// All distinct valid web links found across lines or whitespace
	QStringList webLinks( const QString& ) ;

	// True when the URL looks like a playlist or channel rather than a single video
	bool isPlaylistLink( const QString& ) ;

	// A short message that floats over the bottom of the window for a moment
	void toast( const QString& ) ;

	// Escape clicks "button" while "container" is on screen (and clicking outside a dialog scrim closes it)
	void closeOnEscape( QWidget * container,QAbstractButton * button ) ;

	// "3 of 8 done · 2 downloading" + contextual Retry failed / Clear done pills
	QWidget * listSummaryBar( QTableWidget *,QWidget * parent,
				  const std::function< int() >& retryFailed,
				  const std::function< int() >& clearDone ) ;

	// The basic downloader reports here, for the taskbar button
	void reportBasicProgress( bool busy,double percent ) ;

	// Shortcuts, taskbar progress, mouse back/forward buttons. Call once, after the pages are built.
	void installExtras( QWidget * window,QTabWidget * pages,QTableWidget * batch,QTableWidget * playlist,
			    const QList< QLineEdit * >& links,const QList< QAbstractButton * >& adds,
			    const std::function< void( const QString& ) >& setTrayTooltip ) ;

	// Search box that hides the library rows that do not match
	QLineEdit * tableFilter( QTableWidget *,int column,QWidget * parent ) ;
}

#endif
