/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"

#include "ui_mainwindow.h"

#include <QApplication>
#include <QClipboard>
#include <QPainter>
#include <QRegularExpression>
#include <QTextBlock>

namespace modern
{
namespace
{
	struct Status
	{
		QString text ;
		QString metric ;
		double percent = -1 ;
		bool failed = false ;
		bool cancelled = false ;
	} ;

	// The log is the only place that knows how a basic download is doing
	Status readLog( const QPlainTextEdit& log )
	{
		static const QRegularExpression percent( "(\\d{1,3}(?:\\.\\d+)?)\\s*%" ) ;
		static const QRegularExpression speed( "(\\d+(?:\\.\\d+)?\\s*[KMGTP]?i?B/s)" ) ;
		static const QRegularExpression eta( "(?:ETA|eta)\\s+([0-9:smh]+)" ) ;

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
				s.failed = line.startsWith( "ERROR" ) ||
					   line.startsWith( "Download Failed" ) ||
					   line.startsWith( QObject::tr( "Download Failed" ) ) ;

				s.cancelled = line.startsWith( "Download Cancelled" ) ||
					      line.startsWith( "Download cancelled" ) ;

				auto isFileLine = line.startsWith( "[download] Destination:" ) ||
						  line.startsWith( "Destination:" ) ||
						  line.startsWith( "[Merger]" ) ||
						  line.startsWith( "[ExtractAudio]" ) ||
						  line.contains( "has already been downloaded" ) ;

				// Older lines are about something that is already finished
				if( !isFileLine ){

					auto m = percent.match( line ) ;

					if( m.hasMatch() ){

						s.percent = qBound( 0.0,m.captured( 1 ).toDouble(),100.0 ) ;

						QStringList parts ;

						parts.append( QString::number( s.percent,'f',0 ) + "%" ) ;

						auto sm = speed.match( line ) ;

						if( sm.hasMatch() ){

							parts.append( sm.captured( 1 ).simplified() ) ;
						}

						auto em = eta.match( line ) ;

						if( em.hasMatch() && em.captured( 1 ) != "Unknown" ){

							parts.append( em.captured( 1 ) ) ;
						}

						s.metric = parts.join( QString::fromUtf8( " \xc2\xb7 " ) ) ;
					}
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
		StatusCard( QWidget * parent,Ui::MainWindow& ui,QWidget * hero,const std::function< void() >& openFolder ) :
			QFrame( parent ),
			m_log( *ui.plainTextEditLogger ),
			m_cancel( *ui.pbCancel ),
			m_url( *ui.lineEditURL ),
			m_download( *ui.pbDownload ),
			m_table( *ui.bdTableWidgetList ),
			m_hero( hero )
		{
			auto update = [ this ](){ this->update() ; } ;

			m_busy = new Ease( this,steady,update ) ;
			m_pop  = new Ease( this,steady + 120,[ this ](){ this->updateIcon() ; } ) ;

			m_pop->setCurve( QEasingCurve::OutBack ) ;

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

				reveal( e ? static_cast< QWidget * >( &m_log ) : m_hero ) ;
			} ) ;

			m_icon->setFixedSize( 24,24 ) ;

			m_folder = new QPushButton( QObject::tr( "Open folder" ),this ) ;

			setRole( m_folder,Role::Ghost,"folder-open" ) ;

			QObject::connect( m_folder,&QPushButton::clicked,this,openFolder ) ;

			m_copy = new QPushButton( this ) ;

			setRole( m_copy,Role::Icon,"copy" ) ;

			QObject::connect( m_copy,&QPushButton::clicked,this,[ this ](){

				QApplication::clipboard()->setText( m_showLog ? m_log.toPlainText() : m_full ) ;

				toast( m_showLog ? QObject::tr( "Log copied" ) : QObject::tr( "Error copied" ) ) ;
			} ) ;

			m_retry = new QPushButton( QObject::tr( "Try again" ),this ) ;

			setRole( m_retry,Role::Ghost,"rotate-ccw" ) ;

			QObject::connect( m_retry,&QPushButton::clicked,this,[ this ](){

				if( m_download.isEnabled() ){

					m_download.click() ;
				}
			} ) ;

			row->addWidget( m_icon ) ;
			row->addWidget( m_text,1 ) ;
			row->addWidget( m_percent ) ;
			row->addWidget( m_copy ) ;
			row->addWidget( m_retry ) ;
			row->addWidget( m_folder ) ;
			row->addWidget( details ) ;

			m_bar = new Progress( this ) ;

			m->addLayout( row ) ;
			m->addWidget( m_bar ) ;

			auto sync = [ this ](){ this->sync() ; } ;

			QObject::connect( &m_log,&QPlainTextEdit::textChanged,this,sync ) ;

			new Watch( this,{ QEvent::LanguageChange },[ this ](){

				m_copy->setToolTip( QObject::tr( "Copy error" ) ) ;
				m_copy->setAccessibleName( QObject::tr( "Copy error" ) ) ;

				this->sync() ;
			} ) ;

			m_copy->setToolTip( QObject::tr( "Copy error" ) ) ;
			m_copy->setAccessibleName( QObject::tr( "Copy error" ) ) ;

			onThemeChanged( this,[ this ](){

				this->updateIcon() ;
				this->update() ;
			} ) ;

			QObject::connect( &m_url,&QLineEdit::textChanged,this,sync ) ;
			new Watch( &m_cancel,{ QEvent::EnabledChange },sync ) ;
			new Watch( &m_download,{ QEvent::EnabledChange },sync ) ;
			new Watch( &m_table,{ QEvent::ShowToParent,QEvent::HideToParent },sync ) ;
			new Watch( m_text,{ QEvent::Resize },[ this ](){ this->elide() ; } ) ;

			this->sync() ;
		}
	protected:
		// Only a hint of a card until there is something to tell
		void paintEvent( QPaintEvent * ) override
		{
			const auto& t = tokens() ;

			auto surface = t.surface ;
			auto border  = t.border ;

			surface.setAlphaF( m_busy->value() ) ;
			border.setAlphaF( 0.5 + 0.5 * m_busy->value() ) ;

			QPainter p( this ) ;

			p.setRenderHint( QPainter::Antialiasing ) ;
			p.setPen( border ) ;
			p.setBrush( surface ) ;
			p.drawRoundedRect( QRectF( this->rect() ).adjusted( 0.5,0.5,-0.5,-0.5 ),14,14 ) ;
		}
	private:
		void updateIcon()
		{
			if( m_state < 0 ){

				return ;
			}

			const char * names[] = { "download","circle-alert","circle-check","circle-x" } ;

			const QColor colors[] = { tokens().accent,tokens().danger,tokens().success,tokens().muted } ;

			auto scale = devicePixelRatioF() ;

			QPixmap canvas( QSize( 24,24 ) * scale ) ;

			canvas.setDevicePixelRatio( scale ) ;
			canvas.fill( Qt::transparent ) ;

			QPainter p( &canvas ) ;

			p.setRenderHint( QPainter::SmoothPixmapTransform ) ;
			p.setOpacity( qBound( 0.0,m_pop->value() * 1.5,1.0 ) ) ;
			p.translate( 12,12 ) ;
			p.scale( m_pop->value(),m_pop->value() ) ;
			p.drawPixmap( QPointF( -10,-10 ),pixmap( names[ m_state ],colors[ m_state ],20 ) ) ;
			p.end() ;

			m_icon->setPixmap( canvas ) ;
		}
		void sync()
		{
			auto s         = readLog( m_log ) ;
			auto busy      = m_cancel.isEnabled() || !m_download.isEnabled() ;
			auto has       = !s.text.isEmpty() ;
			auto showTable = !m_table.isHidden() ;

			this->setVisible( has ) ;

			m_log.setVisible( m_showLog && has && !showTable ) ;

			m_hero->setVisible( !( m_showLog && has ) && !showTable ) ;

			if( m_cancel.isEnabled() && !m_cancel.property( "modernListOnly" ).toBool() ){

				m_started = true ;
			}

			// Until something was downloaded the log only has version checks
			m_full = m_started || busy || s.failed ? s.text : QObject::tr( "Ready" ) ;

			// "[download] 12%": the tag is only useful in the log
			auto end = m_full.startsWith( '[' ) ? m_full.indexOf( "] " ) : -1 ;

			if( end > 0 && end < 30 && m_full.size() > end + 2 ){

				m_full = m_full.mid( end + 2 ).trimmed() ;
			}

			auto running = busy && s.percent >= 0 ;

			m_bar->setVisible( busy ) ;
			m_percent->setVisible( running ) ;

			if( running ){

				m_bar->setValue( s.percent ) ;
				m_percent->setText( s.metric.isEmpty() ? QString::number( s.percent,'f',0 ) + "%" : s.metric ) ;
			}else{
				m_bar->setValue( -1 ) ;
			}

			auto state = busy ? 0 : s.failed ? 1 : s.cancelled ? 3 : 2 ;

			if( state != m_state ){

				m_state = state ;

				m_pop->set( 0.4 ) ;
				m_pop->to( 1 ) ;
			}

			m_busy->to( busy || s.failed || m_started ) ;

			m_folder->setVisible( m_started && state == 2 && !showTable ) ;

			auto canCopyLog = m_showLog && has && !showTable ;
			auto canCopyErr = m_started && state == 1 && !showTable ;

			m_copy->setVisible( canCopyLog || canCopyErr ) ;
			m_copy->setToolTip( canCopyLog ? QObject::tr( "Copy log" ) : QObject::tr( "Copy error" ) ) ;
			m_copy->setAccessibleName( canCopyLog ? QObject::tr( "Copy log" ) : QObject::tr( "Copy error" ) ) ;

			m_retry->setVisible( m_started && ( state == 1 || state == 3 ) && !showTable &&
					     m_download.isEnabled() && !m_url.text().trimmed().isEmpty() ) ;

			reportBasicProgress( busy && m_started,running ? s.percent : -1 ) ;

			this->elide() ;
		}
		void elide()
		{
			m_text->setText( m_text->fontMetrics().elidedText( m_full,Qt::ElideRight,qMax( 0,m_text->width() ) ) ) ;
			m_text->setToolTip( m_full ) ;
		}
		QPlainTextEdit& m_log ;
		QPushButton& m_cancel ;
		QLineEdit& m_url ;
		QPushButton& m_download ;
		QTableWidget& m_table ;
		QWidget * m_hero ;
		QLabel * m_icon ;
		QLabel * m_text ;
		QLabel * m_percent ;
		QPushButton * m_folder ;
		QPushButton * m_copy ;
		QPushButton * m_retry ;
		Ease * m_busy ;
		Ease * m_pop ;
		Progress * m_bar ;
		QString m_full ;
		bool m_showLog = false ;
		bool m_started = false ;
		int m_state = -1 ;
	} ;
}

void buildDownloadPage( Ui::MainWindow& ui,const std::function< void() >& openFolder )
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

	auto openPlaylist = [ &ui ]( const QString& link ){

		ui.tabWidget->setCurrentIndex( 2 ) ;
		ui.lineEditPLUrl->setText( link ) ;
		ui.lineEditPLUrl->setFocus() ;

		if( ui.pbPLGetList->isEnabled() ){

			ui.pbPLGetList->click() ;
		}
	} ;

	auto field = urlField( page,ui.lineEditURL,QObject::tr( "Paste a video or music link" ),
			       { ui.pbPasteClipboard,ui.pbBasicDownloaderPlay,ui.pbCancel,ui.pbDownload },
			       openPlaylist ) ;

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

	onThemeChanged( art,[ art ](){

		art->setPixmap( pixmap( "download",tokens().border,84 ) ) ;
	} ) ;

	auto steps = caption( QObject::tr( "Paste a link, pick a format, press Download" ),hero ) ;

	steps->setAlignment( Qt::AlignCenter ) ;

	h->addStretch() ;
	h->addWidget( art ) ;
	h->addSpacing( 12 ) ;
	h->addWidget( steps ) ;

	auto tip = caption( QObject::tr( "Press F1 to see the keyboard shortcuts" ),hero ) ;

	tip->setAlignment( Qt::AlignCenter ) ;

	h->addSpacing( 2 ) ;
	h->addWidget( tip ) ;
	h->addStretch() ;

	styleTable( ui.bdTableWidgetList,44 ) ;
	installPlainRows( ui.bdTableWidgetList ) ;

	m->addWidget( heading( QObject::tr( "What do you want to download?" ),page ) ) ;
	m->addSpacing( 4 ) ;
	m->addWidget( field ) ;
	m->addWidget( formats ) ;
	m->addWidget( new StatusCard( page,ui,hero,openFolder ) ) ;
	m->addWidget( ui.bdTableWidgetList,1 ) ;
	m->addWidget( ui.plainTextEditLogger,1 ) ;
	m->addWidget( hero,1 ) ;
}
}
