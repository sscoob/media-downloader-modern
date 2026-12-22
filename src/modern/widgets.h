/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#ifndef MODERN_WIDGETS_H
#define MODERN_WIDGETS_H

#include "textparse.h"
#include "extras.h"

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

// Keep secondary actions reachable in narrow toolbars.
void compactAction( QWidget * page,QPushButton * button ) ;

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

	// Optional inline row card actions for batch and playlist rows.
	struct RowCardActions
	{
		std::function< void( int row ) > retry ;
		std::function< void( int row ) > open ;
		std::function< void( int row ) > reveal ;
		std::function< void( int row ) > remove ;
		std::function< void( int row ) > cancel ;
	} ;

	// Card style rows for the batch and playlist tables
	void installRowDelegate( QTableWidget * ) ;
	void installRowDelegate( QTableWidget *,const RowCardActions& actions ) ;

	// One line rows for every other table. "leading" lines up the second column instead of centering it.
	void installPlainRows( QTableWidget *,bool leading = false ) ;
}

#endif
