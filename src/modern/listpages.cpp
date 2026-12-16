/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"

#include "ui_mainwindow.h"

#include <QApplication>
#include <QKeyEvent>
#include <QShortcut>

namespace modern
{
namespace
{
	QHBoxLayout * buttonRow( const QList< QWidget * >& widgets )
	{
		auto m = new QHBoxLayout() ;

		m->setSpacing( 8 ) ;
		m->addStretch() ;

		for( auto it : widgets ){

			m->addWidget( it ) ;
		}

		return m ;
	}

	QVBoxLayout * advancedLayout( QFrame * frame )
	{
		auto m = new QVBoxLayout( frame ) ;

		m->setContentsMargins( 18,14,14,14 ) ;
		m->setSpacing( 10 ) ;

		return m ;
	}

	QHBoxLayout * header( const QString& title,QWidget * page,QTableWidget * table,const QList< QWidget * >& buttons,
			      const std::function< int() >& retryFailed,const std::function< int() >& clearDone )
	{
		auto m = new QHBoxLayout() ;

		m->setSpacing( 8 ) ;

		auto titles = new QVBoxLayout() ;

		titles->setSpacing( 2 ) ;
		titles->addWidget( heading( title,page ) ) ;
		titles->addWidget( listSummaryBar( table,page,retryFailed,clearDone ) ) ;

		m->addLayout( titles,1 ) ;

		for( auto it : buttons ){

			m->addWidget( it ) ;
		}

		return m ;
	}

	void bindDeleteKey( QTableWidget * table )
	{
		auto del = new QShortcut( QKeySequence( Qt::Key_Delete ),table ) ;
		del->setContext( Qt::WidgetShortcut ) ;

		QObject::connect( del,&QShortcut::activated,table,[ table ](){

			auto win = table->window() ;

			if( win && !hasActiveOverlay( win ) ){

				QKeyEvent ev( QEvent::KeyPress,Qt::Key_D,Qt::ControlModifier ) ;
				QApplication::sendEvent( win,&ev ) ;
			}
		} ) ;
	}
}

void buildBatchPage( Ui::MainWindow& ui,const std::function< int() >& retryFailed,const std::function< int() >& clearDone )
{
	auto page = ui.tabBatchDownloader ;

	ui.pbBDQuit->hide() ;
	ui.labelBDEnterUrl->setMaximumSize( 0,0 ) ;

	setRole( ui.pbBDPasteClipboard,Role::Icon,"clipboard-paste" ) ;
	setRole( ui.pbBDAdd,Role::Secondary,"plus" ) ;
	setRole( ui.pbBDDownload,Role::Primary,"download" ) ;
	setRole( ui.pbBDCancel,Role::Danger,"x" ) ;
	setRole( ui.pbBDOptionsHistory,Role::Icon,"history" ) ;
	setRole( ui.pbBDOptionsDownload,Role::Icon,"settings" ) ;

	relabel( ui.pbBDAdd,"Add Url To List",QObject::tr( "Add" ) ) ;
	relabel( ui.pbBDDownload,"Download",QObject::tr( "Download all" ) ) ;
	relabel( ui.labelBDEnterOptions,"Download Options:",QObject::tr( "Options" ) ) ;
	relabel( ui.labelBDEngineName,"Engine Name:",QObject::tr( "Engine" ) ) ;

	hideWhenDisabled( ui.pbBDCancel ) ;

	auto m = pageLayout( page ) ;

	auto field = urlField( page,ui.lineEditBDUrl,QObject::tr( "Paste a link, then press Add" ),
			       { ui.pbBDPasteClipboard,ui.pbBDAdd } ) ;

	auto advanced = card( page ) ;
	auto a        = advancedLayout( advanced ) ;

	auto monitor = new QLabel( QObject::tr( "Watch clipboard" ),advanced ) ;

	ui.cbBDMonitorClipboardContent->setAccessibleName( ui.cbBDMonitorClipboardContent->toolTip() ) ;

	auto help = caption( QObject::tr( "Links you copy are added to the list on their own" ),advanced ) ;

	a->addWidget( formRow( advanced,ui.labelBDEngineName,{ ui.cbEngineTypeBD } ) ) ;
	a->addWidget( formRow( advanced,ui.labelBDEnterOptions,{ ui.lineEditBDUrlOptions,ui.pbBDOptionsHistory,ui.pbBDOptionsDownload } ) ) ;
	a->addWidget( formRow( advanced,monitor,{ help,ui.cbBDMonitorClipboardContent } ) ) ;

	auto formats = formatBar( page,ui.lineEditBDUrlOptions,ui.cbEngineTypeBD,ui.pbBDOptions,advanced ) ;

	styleTable( ui.tableWidgetBD ) ;
	installRowDelegate( ui.tableWidgetBD ) ;
	bindDeleteKey( ui.tableWidgetBD ) ;
	emptyState( ui.tableWidgetBD,"list-plus",QObject::tr( "Your list is empty" ),
		    QObject::tr( "Add links above. Right click here for more actions." ) ) ;

	m->addLayout( header( QObject::tr( "Download many at once" ),page,ui.tableWidgetBD,{ ui.pbBDCancel,ui.pbBDDownload },retryFailed,clearDone ) ) ;
	m->addSpacing( 4 ) ;
	m->addWidget( field ) ;
	m->addWidget( formats ) ;
	m->addWidget( ui.tableWidgetBD,1 ) ;

	// Full page view with formats, subtitles, comments or the history of a list entry
	auto frame = new QVBoxLayout( ui.BDFrame ) ;

	frame->setContentsMargins( 32,28,32,24 ) ;
	frame->setSpacing( 14 ) ;

	ui.BDFrame->setFrameShape( QFrame::NoFrame ) ;

	setRole( ui.pbBatchDownloaderSet,Role::Primary ) ;
	setRole( ui.pbCancelBatchDownloder,Role::Secondary ) ;

	styleTable( ui.TableWidgetBatchDownloaderList,44 ) ;
	installPlainRows( ui.TableWidgetBatchDownloaderList ) ;

	frame->addWidget( ui.TableWidgetBatchDownloaderList,1 ) ;
	frame->addLayout( buttonRow( { ui.pbCancelBatchDownloder,ui.pbBatchDownloaderSet } ) ) ;

	closeOnEscape( fullPageOverlay( page,ui.BDFrame ),ui.pbCancelBatchDownloder ) ;

	// Rename and time interval dialogs share one backdrop and their buttons
	auto dialog = overlay( page,ui.labelWidgetOverMainTable ) ;

	closeOnEscape( dialog,ui.pbCancelSetTimeInterval ) ;

	auto d = new QVBoxLayout( dialog ) ;

	d->setContentsMargins( 24,22,24,22 ) ;
	d->setSpacing( 12 ) ;

	auto line = []( QLabel * label,QWidget * w ){

		label->setAlignment( Qt::AlignLeading | Qt::AlignVCenter ) ;
		label->setWordWrap( true ) ;

		auto r = new QHBoxLayout() ;

		r->addWidget( label,1 ) ;
		r->addWidget( w,1 ) ;

		return r ;
	} ;

	relabel( ui.label_8,"Time Interval Start Time(HH:MM:SS):",QObject::tr( "Start time (HH:MM:SS)" ) ) ;
	relabel( ui.label_9,"Time Interval End Time(HH:MM:SS):",QObject::tr( "End time (HH:MM:SS)" ) ) ;
	relabel( ui.label_7,"Chapters(Comma Separated):",QObject::tr( "Chapters (separated by commas)" ) ) ;

	ui.labelBDSetNewFileName->setAlignment( Qt::AlignLeading | Qt::AlignVCenter ) ;
	ui.labelBDSetNewFileName->setProperty( "modern","section" ) ;
	ui.labelBDSetNewFileName->setWordWrap( true ) ;

	ui.plainTextEditBD->setMaximumHeight( 96 ) ;

	setRole( ui.pbSetTimeIntervals,Role::Primary ) ;
	setRole( ui.pbCancelSetTimeInterval,Role::Secondary ) ;

	d->addWidget( ui.labelBDSetNewFileName ) ;
	d->addWidget( ui.plainTextEditBD ) ;
	d->addLayout( line( ui.label_8,ui.lineEditStartTimeInterval ) ) ;
	d->addLayout( line( ui.label_9,ui.lineEditEndTimeInterval ) ) ;
	d->addLayout( line( ui.label_7,ui.lineEditChapters ) ) ;
	d->addWidget( ui.cbSplitByChapters ) ;
	d->addSpacing( 4 ) ;
	d->addLayout( buttonRow( { ui.pbCancelSetTimeInterval,ui.pbSetTimeIntervals } ) ) ;
}

void buildPlaylistPage( Ui::MainWindow& ui,const std::function< int() >& retryFailed,const std::function< int() >& clearDone )
{
	auto page = ui.tabPlayListDownloader ;

	ui.pbPLQuit->hide() ;
	ui.labelPLEnterUrl->setMaximumSize( 0,0 ) ;

	setRole( ui.pbPLPasteClipboard,Role::Icon,"clipboard-paste" ) ;
	setRole( ui.pbPlSubscription,Role::Icon,"bookmark" ) ;
	setRole( ui.pbPLGetList,Role::Secondary,"list" ) ;
	setRole( ui.pbPLDownload,Role::Primary,"download" ) ;
	setRole( ui.pbPLCancel,Role::Danger,"x" ) ;
	setRole( ui.pbPLChangeTableSize,Role::Ghost ) ;

	relabel( ui.pbPLChangeTableSize,"Hide",QCoreApplication::translate( "MainWindow","Hide Controls" ) ) ;
	setRole( ui.pbPLRangeHistory,Role::Icon,"history" ) ;
	setRole( ui.pbPLOptionsHistory,Role::Icon,"history" ) ;
	setRole( ui.pbPLDownloadOptions,Role::Icon,"settings" ) ;
	setRole( ui.pbClearArchiveFile,Role::Icon,"eraser" ) ;

	relabel( ui.pbPLGetList,"Get List",QObject::tr( "Load playlist" ) ) ;
	relabel( ui.pbPLDownload,"Download",QObject::tr( "Download all" ) ) ;
	relabel( ui.labelPLEnterUrlRange,"Get List Options:",QObject::tr( "List options" ) ) ;
	relabel( ui.labelPLEnterOptions,"Download Options:",QObject::tr( "Options" ) ) ;
	relabel( ui.labelPLEngineName,"Engine Name:",QObject::tr( "Engine" ) ) ;

	hideWhenDisabled( ui.pbPLCancel ) ;

	auto m = pageLayout( page ) ;

	auto field = urlField( page,ui.lineEditPLUrl,QObject::tr( "Paste a playlist or channel link" ),
			       { ui.pbPLPasteClipboard,ui.pbPlSubscription,ui.pbPLGetList } ) ;

	// The download code hides only some of the controls, hide the whole bar with them
	showTogether( ui.pbPLPasteClipboard,field ) ;

	auto advanced = card( page ) ;
	auto a        = advancedLayout( advanced ) ;

	a->addWidget( formRow( advanced,ui.labelPLEngineName,{ ui.cbEngineTypePD } ) ) ;
	a->addWidget( formRow( advanced,ui.labelPLEnterOptions,{ ui.lineEditPLUrlOptions,ui.pbPLOptionsHistory,ui.pbPLDownloadOptions } ) ) ;
	a->addWidget( formRow( advanced,ui.labelPLEnterUrlRange,{ ui.lineEditPLDownloadRange,ui.pbPLRangeHistory,ui.pbClearArchiveFile } ) ) ;

	auto formats = formatBar( page,ui.lineEditPLUrlOptions,ui.cbEngineTypePD,ui.pbPLOptions,advanced ) ;

	styleTable( ui.tableWidgetPl ) ;
	installRowDelegate( ui.tableWidgetPl ) ;
	bindDeleteKey( ui.tableWidgetPl ) ;
	emptyState( ui.tableWidgetPl,"list-video",QObject::tr( "No playlist loaded" ),
		    QObject::tr( "Paste a link above and press Load playlist." ) ) ;

	QObject::connect( ui.lineEditPLUrl,&QLineEdit::returnPressed,page,[ &ui ](){

		if( ui.pbPLGetList->isEnabled() && !ui.lineEditPLUrl->text().trimmed().isEmpty() ){

			ui.pbPLGetList->click() ;
		}
	} ) ;

	m->addLayout( header( QObject::tr( "Download a playlist" ),page,ui.tableWidgetPl,{ ui.pbPLChangeTableSize,ui.pbPLCancel,ui.pbPLDownload },retryFailed,clearDone ) ) ;
	m->addSpacing( 4 ) ;
	m->addWidget( field ) ;
	m->addWidget( formats ) ;
	m->addWidget( ui.tableWidgetPl,1 ) ;

	// Saved playlists (subscriptions)
	auto parent = ui.widgetPlDownloader ;
	auto s      = new QVBoxLayout( parent ) ;

	s->setContentsMargins( 32,28,32,24 ) ;
	s->setSpacing( 12 ) ;

	relabel( ui.labelPlSubscriptionUiName,"Ui Name",QObject::tr( "Name" ) ) ;
	relabel( ui.labelPlSubscriptionUrl,"Url",QObject::tr( "Link" ) ) ;

	setRole( ui.pbPlSubscriptionAdd,Role::Primary,"plus" ) ;
	setRole( ui.pbPlSubscriptionDone,Role::Secondary ) ;

	styleTable( ui.tableWidgetPlDownloaderSubscription,44 ) ;
	installPlainRows( ui.tableWidgetPlDownloaderSubscription ) ;

	s->addWidget( heading( QObject::tr( "Saved playlists" ),parent ) ) ;
	s->addWidget( ui.tableWidgetPlDownloaderSubscription,1 ) ;
	s->addWidget( formRow( parent,ui.labelPlSubscriptionUiName,{ ui.lineEditPlSubscriptionUiName } ) ) ;
	s->addWidget( formRow( parent,ui.labelPlSubscriptionUrl,{ ui.lineEditPlSubscriptionUrl } ) ) ;
	s->addWidget( formRow( parent,ui.labelPlSubscriptionListOptions,{ ui.lineEditPlSubscriptionGetListOptions } ) ) ;
	s->addLayout( buttonRow( { ui.pbPlSubscriptionDone,ui.pbPlSubscriptionAdd } ) ) ;

	closeOnEscape( fullPageOverlay( page,parent ),ui.pbPlSubscriptionDone ) ;
}
}
