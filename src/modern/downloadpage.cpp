/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"

#include "ui_mainwindow.h"

#include <QProgressBar>
#include <QRegularExpression>
#include <QTextBlock>

namespace modern
{
namespace
{
	struct Status
	{
		QString text ;
		double percent = -1 ;
		bool failed = false ;
	} ;

	// The log is the only place that knows how a basic download is doing
	Status readLog( const QPlainTextEdit& log )
	{
		static const QRegularExpression percent( "(\\d{1,3}(?:\\.\\d+)?)\\s*%" ) ;

		Status s ;

		// Recovered errors are followed by newer lines, so only the last report counts
		auto block = log.document()->lastBlock() ;

		for( int i = 0 ; i < 40 && block.isValid() ; i++,block = block.previous() ){

			auto line = block.text().trimmed() ;

			if( line.startsWith( "[media-downloader]" ) ){

				line = line.mid( 18 ).trimmed() ;
			}

			if( line.isEmpty() || line.startsWith( "cmd:" ) || line.startsWith( "***" ) || line.startsWith( "---" ) ){

				continue ;
			}

			if( s.text.isEmpty() ){

				s.text   = line ;
				s.failed = line.startsWith( "ERROR" ) || line.startsWith( QObject::tr( "Download Failed" ) ) ;

				// Older lines are about something that is already finished
				auto m = percent.match( line ) ;

				if( m.hasMatch() ){

					s.percent = qBound( 0.0,m.captured( 1 ).toDouble(),100.0 ) ;
				}
			}

			if( !s.failed ){

				break ;
			}

			// The reason is more useful than the error code
			if( line.startsWith( "ERROR" ) ){

				s.text = line ;

				break ;
			}
		}

		return s ;
	}

	class StatusCard : public QFrame
	{
	public:
		StatusCard( QWidget * parent,Ui::MainWindow& ui,QWidget * hero ) :
			QFrame( parent ),
			m_log( *ui.plainTextEditLogger ),
			m_cancel( *ui.pbCancel ),
			m_download( *ui.pbDownload ),
			m_table( *ui.bdTableWidgetList ),
			m_hero( hero )
		{
			this->setProperty( "modern","card" ) ;

			auto m = new QVBoxLayout( this ) ;

			m->setContentsMargins( 18,12,12,14 ) ;
			m->setSpacing( 10 ) ;

			auto row = new QHBoxLayout() ;

			row->setSpacing( 10 ) ;

			m_icon = new QLabel( this ) ;
			m_text = new QLabel( this ) ;

			m_text->setSizePolicy( QSizePolicy::Ignored,QSizePolicy::Preferred ) ;

			m_percent = new QLabel( this ) ;
			m_percent->setProperty( "modern","section" ) ;

			auto details = new QPushButton( QObject::tr( "Details" ),this ) ;

			setRole( details,Role::Ghost,"terminal" ) ;

			details->setCheckable( true ) ;

			QObject::connect( details,&QPushButton::toggled,this,[ this ]( bool e ){

				m_showLog = e ;
				this->sync() ;
			} ) ;

			row->addWidget( m_icon ) ;
			row->addWidget( m_text,1 ) ;
			row->addWidget( m_percent ) ;
			row->addWidget( details ) ;

			m_bar = new QProgressBar( this ) ;

			m_bar->setTextVisible( false ) ;

			m->addLayout( row ) ;
			m->addWidget( m_bar ) ;

			auto sync = [ this ](){ this->sync() ; } ;

			QObject::connect( &m_log,&QPlainTextEdit::textChanged,this,sync ) ;

			new Watch( &m_cancel,{ QEvent::EnabledChange },sync ) ;
			new Watch( &m_download,{ QEvent::EnabledChange },sync ) ;
			new Watch( &m_table,{ QEvent::ShowToParent,QEvent::HideToParent },sync ) ;
			new Watch( m_text,{ QEvent::Resize },[ this ](){ this->elide() ; } ) ;

			this->sync() ;
		}
	private:
		void sync()
		{
			auto s         = readLog( m_log ) ;
			auto busy      = m_cancel.isEnabled() || !m_download.isEnabled() ;
			auto has       = !s.text.isEmpty() ;
			auto showTable = !m_table.isHidden() ;

			this->setVisible( has ) ;

			m_log.setVisible( m_showLog && has && !showTable ) ;

			m_hero->setVisible( !( m_showLog && has ) && !showTable ) ;

			if( m_cancel.isEnabled() ){

				m_started = true ;
			}

			// Until something was downloaded the log only has version checks
			m_full = m_started || busy || s.failed ? s.text : QObject::tr( "Ready" ) ;

			auto running = busy && s.percent >= 0 ;

			m_bar->setVisible( busy ) ;
			m_percent->setVisible( running ) ;

			if( running ){

				m_bar->setRange( 0,1000 ) ;
				m_bar->setValue( qRound( s.percent * 10 ) ) ;
				m_percent->setText( QString::number( s.percent,'f',0 ) + "%" ) ;
			}else{
				// 0,0 is a moving bar: working, but no numbers yet
				m_bar->setRange( 0,busy ? 0 : 1000 ) ;
			}

			auto state = busy ? 0 : s.failed ? 1 : 2 ;

			if( state != m_state ){

				m_state = state ;

				const char * names[] = { "download","circle-alert","circle-check" } ;

				const QColor colors[] = { tokens().accent,tokens().danger,tokens().success } ;

				m_icon->setPixmap( pixmap( names[ state ],colors[ state ],20 ) ) ;
			}

			this->elide() ;
		}
		void elide()
		{
			m_text->setText( m_text->fontMetrics().elidedText( m_full,Qt::ElideRight,qMax( 0,m_text->width() ) ) ) ;
			m_text->setToolTip( m_full ) ;
		}
		QPlainTextEdit& m_log ;
		QPushButton& m_cancel ;
		QPushButton& m_download ;
		QTableWidget& m_table ;
		QWidget * m_hero ;
		QLabel * m_icon ;
		QLabel * m_text ;
		QLabel * m_percent ;
		QProgressBar * m_bar ;
		QString m_full ;
		bool m_showLog = false ;
		bool m_started = false ;
		int m_state = -1 ;
	} ;
}

void buildDownloadPage( Ui::MainWindow& ui )
{
	auto page = ui.tabBasickDownloader ;
	auto m    = pageLayout( page ) ;

	ui.pbQuit->hide() ;
	ui.label->hide() ;

	setRole( ui.pbPasteClipboard,Role::Icon,"clipboard-paste" ) ;
	setRole( ui.pbBasicDownloaderPlay,Role::Icon,"play" ) ;
	setRole( ui.pbDownload,Role::Primary,"download" ) ;
	setRole( ui.pbCancel,Role::Danger,"x" ) ;
	setRole( ui.pbList,Role::Ghost,"list" ) ;
	setRole( ui.pbOptionsHistory,Role::Icon,"history" ) ;
	setRole( ui.pbOptionsDownloadOptions,Role::Icon,"settings" ) ;

	relabel( ui.pbList,"Get List",QObject::tr( "Show all formats" ) ) ;
	relabel( ui.label_2,"Download Options:",QObject::tr( "Options" ) ) ;
	relabel( ui.labelEngineName,"Engine Name:",QObject::tr( "Engine" ) ) ;

	hideWhenDisabled( ui.pbCancel ) ;

	auto field = urlField( page,ui.lineEditURL,QObject::tr( "Paste a video or music link" ),
			       { ui.pbPasteClipboard,ui.pbBasicDownloaderPlay,ui.pbCancel,ui.pbDownload } ) ;

	auto advanced = card( page ) ;
	auto a        = new QVBoxLayout( advanced ) ;

	a->setContentsMargins( 18,14,14,14 ) ;
	a->setSpacing( 10 ) ;

	a->addWidget( formRow( advanced,ui.labelEngineName,{ ui.cbEngineType,ui.pbList } ) ) ;
	a->addWidget( formRow( advanced,ui.label_2,{ ui.lineEditOptions,ui.pbOptionsHistory,ui.pbOptionsDownloadOptions } ) ) ;

	auto formats = formatBar( page,ui.lineEditOptions,ui.cbEngineType,ui.pbEntries,advanced ) ;

	ui.plainTextEditLogger->setProperty( "modern","log" ) ;

	QFont mono( "Cascadia Mono" ) ;

	mono.setStyleHint( QFont::Monospace ) ;
	mono.setPointSizeF( 9 ) ;

	ui.plainTextEditLogger->setFont( mono ) ;

	auto hero = new QWidget( page ) ;
	auto h    = new QVBoxLayout( hero ) ;

	auto art = new QLabel( hero ) ;

	art->setPixmap( pixmap( "download",tokens().border,84 ) ) ;
	art->setAlignment( Qt::AlignCenter ) ;

	auto steps = caption( QObject::tr( "Paste a link, pick a format, press Download" ),hero ) ;

	steps->setAlignment( Qt::AlignCenter ) ;

	h->addStretch() ;
	h->addWidget( art ) ;
	h->addSpacing( 12 ) ;
	h->addWidget( steps ) ;
	h->addStretch() ;

	styleTable( ui.bdTableWidgetList,44 ) ;

	m->addWidget( heading( QObject::tr( "What do you want to download?" ),page ) ) ;
	m->addSpacing( 4 ) ;
	m->addWidget( field ) ;
	m->addWidget( formats ) ;
	m->addWidget( advanced ) ;
	m->addWidget( new StatusCard( page,ui,hero ) ) ;
	m->addWidget( ui.bdTableWidgetList,1 ) ;
	m->addWidget( ui.plainTextEditLogger,1 ) ;
	m->addWidget( hero,1 ) ;
}
}
