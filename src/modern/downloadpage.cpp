/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"
#include "extras.h"

#include "ui_mainwindow.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFileInfo>
#include <QPainter>
#include <QPointer>
#include <QRadialGradient>
#include <QStorageInfo>
#include <QUrl>

namespace modern
{
namespace
{
	enum class CardState
	{
		None = -1,
		Running = 0,
		Failed = 1,
		Succeeded = 2,
		Cancelled = 3
	} ;

	class StatusCard : public QFrame
	{
	public:
		StatusCard( QWidget * parent,Ui::MainWindow& ui,QWidget * hero,QWidget * filler,const ShellActions& actions ) :
			QFrame( parent ),
			m_log( *ui.plainTextEditLogger ),
			m_cancel( *ui.pbCancel ),
			m_url( *ui.lineEditURL ),
			m_download( *ui.pbDownload ),
			m_table( *ui.bdTableWidgetList ),
			m_hero( hero ),
			m_filler( filler ),
			m_openFolder( actions.openFolder ),
			m_lastFilePath( actions.basicLastFilePath )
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
			m_text->setTextFormat( Qt::PlainText ) ;

			m_text->setSizePolicy( QSizePolicy::Ignored,QSizePolicy::Preferred ) ;

			m_percent = new QLabel( this ) ;
			m_percent->setProperty( "modern","pill" ) ;
			m_percent->setSizePolicy( QSizePolicy::Maximum,QSizePolicy::Fixed ) ;

			auto details = new QPushButton( QObject::tr( "Details" ),this ) ;

			setRole( details,Role::Ghost,"terminal" ) ;

			details->setCheckable( true ) ;

			QObject::connect( details,&QPushButton::toggled,this,[ this ]( bool e ){

				m_showLog = e ;
				this->sync() ;

				reveal( e ? static_cast< QWidget * >( &m_log ) : m_hero ) ;
			} ) ;

			m_icon->setFixedSize( 24,24 ) ;

			m_openFile = new QPushButton( QObject::tr( "Open file" ),this ) ;

			setRole( m_openFile,Role::Secondary,"play" ) ;

			QObject::connect( m_openFile,&QPushButton::clicked,this,[ this ](){

				if( m_lastFilePath ){

					const auto path = m_lastFilePath() ;

					if( !path.isEmpty() && QFileInfo::exists( path ) ){

						QDesktopServices::openUrl( QUrl::fromLocalFile( path ) ) ;
					}
				}
			} ) ;

			m_folder = new QPushButton( QObject::tr( "Open folder" ),this ) ;

			setRole( m_folder,Role::Ghost,"folder-open" ) ;

			QObject::connect( m_folder,&QPushButton::clicked,this,[ this ](){

				if( m_openFolder ){

					m_openFolder() ;
				}
			} ) ;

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
			row->addWidget( m_openFile ) ;
			row->addWidget( m_folder ) ;
			row->addWidget( details ) ;

			m_hint = caption( QString(),this ) ;
			m_hint->setWordWrap( true ) ;
			m_hint->hide() ;

			m_bar = new Progress( this ) ;

			m->addLayout( row ) ;
			m->addWidget( m_hint ) ;
			m->addWidget( m_bar ) ;

			auto sync = [ this ](){ this->sync() ; } ;

			QObject::connect( &m_log,&QPlainTextEdit::textChanged,this,later( this,40,sync ) ) ;

			new Watch( this,{ QEvent::LanguageChange },sync ) ;

			onThemeChanged( this,[ this ](){

				this->updateIcon() ;
				this->update() ;
			} ) ;

			QObject::connect( &m_url,&QLineEdit::textChanged,this,[ this ](){

				if( m_state == CardState::Failed || m_state == CardState::Cancelled ){

					m_retry->setVisible( m_started && m_table.isHidden() && m_download.isEnabled() &&
							     !m_url.text().trimmed().isEmpty() ) ;
				}
			} ) ;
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
			const qreal bv = m_busy->value() ;

			QColor surface = t.surface ;
			QColor border  = t.border ;

			if( m_started ){

				if( m_state == CardState::Running ){

					surface = blend( t.surface,t.accent,t.dark ? 0.06 : 0.04 ) ;
					border  = blend( t.border,t.accent,t.dark ? 0.42 : 0.36 ) ;
				}else if( m_state == CardState::Succeeded ){

					surface = blend( t.surface,t.success,t.dark ? 0.07 : 0.05 ) ;
					border  = blend( t.border,t.success,t.dark ? 0.45 : 0.38 ) ;
				}else if( m_state == CardState::Failed ){

					surface = blend( t.surface,t.danger,t.dark ? 0.07 : 0.05 ) ;
					border  = blend( t.border,t.danger,t.dark ? 0.48 : 0.40 ) ;
				}
			}

			surface.setAlphaF( bv ) ;
			border.setAlphaF( 0.5 + 0.5 * bv ) ;

			const QRectF r = QRectF( this->rect() ).adjusted( 0.5,0.5,-0.5,-0.5 ) ;

			QPainter p( this ) ;

			p.setRenderHint( QPainter::Antialiasing ) ;
			p.setPen( border ) ;
			p.setBrush( surface ) ;
			p.drawRoundedRect( r,14,14 ) ;

			if( t.dark && bv > 0.2 ){

				p.setPen( QPen( QColor( 255,255,255,qRound( 18 * bv ) ),1.0 ) ) ;
				p.drawLine( QPointF( r.left() + 14.0,r.top() + 1.0 ),
					    QPointF( r.right() - 14.0,r.top() + 1.0 ) ) ;
			}
		}
	private:
		void updateIcon()
		{
			if( m_state == CardState::None ){

				return ;
			}

			const int idx = static_cast< int >( m_state ) ;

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
			p.drawPixmap( QPointF( -10,-10 ),pixmap( names[ idx ],colors[ idx ],20 ) ) ;
			p.end() ;

			m_icon->setPixmap( canvas ) ;
		}
		void sync()
		{
			auto s         = parseBasicLog( m_log ) ;
			auto busy      = isBasicDownloadRunning( &m_cancel ) ;
			auto has       = !s.text.isEmpty() || busy ;
			auto showTable = !m_table.isHidden() ;

			this->setVisible( has ) ;

			m_log.setVisible( m_showLog && has && !showTable ) ;

			const bool showHero = !( m_showLog && has ) && !showTable && !busy ;
			m_hero->setVisible( showHero ) ;
			if( m_filler ){

				m_filler->setVisible( !showHero && !m_log.isVisible() && !showTable ) ;
			}

			if( busy ){

				m_started = true ;
			}

			auto running = busy && s.percent >= 0 ;

			if( busy && s.text.isEmpty() ){

				m_full = QObject::tr( "Starting download..." ) ;
			}else{
				// Until something was downloaded the log only has version checks
				m_full = m_started || busy || s.failed ? s.text : QObject::tr( "Ready" ) ;

				// "[download] 12%": the tag is only useful in the log
				auto end = m_full.startsWith( '[' ) ? m_full.indexOf( "] " ) : -1 ;

				if( end > 0 && end < 30 && m_full.size() > end + 2 ){

					m_full = m_full.mid( end + 2 ).trimmed() ;
				}

				// Avoid repeating raw "% of ... at ... ETA ..." on both sides when the metric pill is visible
				if( running && !s.metric.isEmpty() && m_full.contains( QLatin1Char( '%' ) ) &&
				    ( m_full.contains( QLatin1String( " of " ) ) || m_full.contains( QLatin1String( "ETA" ) ) ) ){

					m_full = QObject::tr( "Downloading..." ) ;
				}
			}

			m_bar->setVisible( busy ) ;
			m_percent->setVisible( running ) ;

			if( running ){

				m_bar->setValue( s.percent ) ;
				m_percent->setText( s.metric.isEmpty() ? QString::number( s.percent,'f',0 ) + "%" : s.metric ) ;
			}else{
				m_bar->setValue( -1 ) ;
			}

			auto state = busy ? CardState::Running
				   : s.failed ? CardState::Failed
				   : s.cancelled ? CardState::Cancelled
				   : CardState::Succeeded ;

			if( state != m_state ){

				m_state = state ;

				m_pop->set( 0.4 ) ;
				m_pop->to( 1 ) ;
			}

			const bool showHint = m_started && state == CardState::Failed && !s.hint.isEmpty() && !showTable ;

			m_hint->setText( s.hint ) ;
			m_hint->setVisible( showHint ) ;

			m_busy->to( busy || s.failed || m_started ) ;

			const bool succeeded = m_started && state == CardState::Succeeded && !showTable ;

			m_folder->setVisible( succeeded && static_cast< bool >( m_openFolder ) ) ;

			bool canOpenFile = false ;

			if( succeeded && m_lastFilePath ){

				const auto path = m_lastFilePath() ;

				canOpenFile = !path.isEmpty() && QFileInfo::exists( path ) ;
			}

			m_openFile->setVisible( canOpenFile ) ;

			auto canCopyLog = m_showLog && has && !showTable ;
			auto canCopyErr = m_started && state == CardState::Failed && !showTable ;

			m_copy->setVisible( canCopyLog || canCopyErr ) ;
			m_copy->setToolTip( canCopyLog ? QObject::tr( "Copy log" ) : QObject::tr( "Copy error" ) ) ;
			m_copy->setAccessibleName( canCopyLog ? QObject::tr( "Copy log" ) : QObject::tr( "Copy error" ) ) ;

			m_retry->setVisible( m_started && ( state == CardState::Failed || state == CardState::Cancelled ) && !showTable &&
					     m_download.isEnabled() && !m_url.text().trimmed().isEmpty() ) ;

			reportBasicProgress( busy && m_started,running ? s.percent : -1 ) ;

			this->elide() ;
		}
		void elide()
		{
			m_text->setText( m_text->fontMetrics().elidedText( m_full,Qt::ElideRight,qMax( 0,m_text->width() ) ) ) ;
			m_text->setToolTip( m_full.toHtmlEscaped() ) ;
		}
		QPlainTextEdit& m_log ;
		QPushButton& m_cancel ;
		QLineEdit& m_url ;
		QPushButton& m_download ;
		QTableWidget& m_table ;
		QWidget * m_hero ;
		QWidget * m_filler = nullptr ;
		QLabel * m_icon ;
		QLabel * m_text ;
		QLabel * m_percent ;
		QLabel * m_hint ;
		QPushButton * m_openFile ;
		QPushButton * m_folder ;
		QPushButton * m_copy ;
		QPushButton * m_retry ;
		std::function< void() > m_openFolder ;
		std::function< QString() > m_lastFilePath ;
		Ease * m_busy ;
		Ease * m_pop ;
		Progress * m_bar ;
		QString m_full ;
		bool m_showLog = false ;
		bool m_started = false ;
		CardState m_state = CardState::None ;
	} ;
}

void buildDownloadPage( Ui::MainWindow& ui,const std::function< void() >& openFolder )
{
	ShellActions a ;

	a.openFolder = openFolder ;
	buildDownloadPage( ui,a ) ;
}

void buildDownloadPage( Ui::MainWindow& ui,const ShellActions& actions )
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

	QPointer< QTabWidget > tabPtr( ui.tabWidget ) ;
	QPointer< QLineEdit > plUrlPtr( ui.lineEditPLUrl ) ;
	QPointer< QPushButton > plGetPtr( ui.pbPLGetList ) ;

	auto openPlaylist = [ tabPtr,plUrlPtr,plGetPtr ]( const QString& link ){

		if( !tabPtr || !plUrlPtr ){

			return ;
		}

		tabPtr->setCurrentIndex( pageIndex( PageIndex::Playlist ) ) ;
		plUrlPtr->setText( link ) ;
		plUrlPtr->setFocus() ;

		if( plGetPtr && plGetPtr->isEnabled() ){

			plGetPtr->click() ;
		}
	} ;

	auto field = urlField( page,ui.lineEditURL,QObject::tr( "Paste a video or music link" ),
			       { ui.pbPasteClipboard,ui.pbBasicDownloaderPlay,ui.pbCancel,ui.pbDownload },
			       openPlaylist ) ;

	auto batchRow = new QWidget( page ) ;
	auto br       = new QHBoxLayout( batchRow ) ;

	br->setContentsMargins( 0,0,0,0 ) ;

	auto batchChip = new QPushButton( batchRow ) ;

	setRole( batchChip,Role::Ghost,"list-plus" ) ;

	br->addWidget( batchChip ) ;
	br->addStretch() ;
	batchRow->hide() ;

	QPointer< QLineEdit > urlEditPtr( ui.lineEditURL ) ;
	QPointer< QLineEdit > bdUrlEditPtr( ui.lineEditBDUrl ) ;
	QPointer< QPushButton > bdAddBtnPtr( ui.pbBDAdd ) ;
	QPointer< QWidget > batchRowPtr( batchRow ) ;
	QPointer< QPushButton > batchChipPtr( batchChip ) ;

	auto syncBatchChip = [ urlEditPtr,batchRowPtr,batchChipPtr ](){

		if( !urlEditPtr || !batchRowPtr || !batchChipPtr ){

			return ;
		}

		const auto links = parseWebLinks( urlEditPtr->text() ) ;

		if( links.size() > 1 ){

			batchChipPtr->setText( QObject::tr( "Move %1 links to Batch" ).arg( links.size() ) ) ;
			batchRowPtr->show() ;
		}else{
			batchRowPtr->hide() ;
		}
	} ;

	QObject::connect( ui.lineEditURL,&QLineEdit::textChanged,batchRow,syncBatchChip ) ;
	new Watch( batchRow,{ QEvent::LanguageChange },syncBatchChip ) ;

	QObject::connect( batchChip,&QPushButton::clicked,batchRow,[ urlEditPtr,bdUrlEditPtr,bdAddBtnPtr,tabPtr ](){

		if( !urlEditPtr || !bdUrlEditPtr || !bdAddBtnPtr || !tabPtr ){

			return ;
		}

		const auto links = parseWebLinks( urlEditPtr->text() ) ;

		if( links.size() > 1 && bdUrlEditPtr->isEnabled() && bdAddBtnPtr->isEnabled() ){

			bdUrlEditPtr->setText( links.join( QLatin1Char( ' ' ) ) ) ;
			bdAddBtnPtr->click() ;
			if( urlEditPtr && tabPtr ){

				urlEditPtr->clear() ;
				tabPtr->setCurrentIndex( pageIndex( PageIndex::Batch ) ) ;
			}
		}
	} ) ;

	auto advanced = card( page ) ;
	auto a        = new QVBoxLayout( advanced ) ;

	a->setContentsMargins( 18,14,14,14 ) ;
	a->setSpacing( 10 ) ;

	a->addWidget( formRow( advanced,ui.labelEngineName,{ ui.cbEngineType,ui.pbList } ) ) ;
	a->addWidget( formRow( advanced,ui.label_2,{ ui.lineEditOptions,ui.pbOptionsHistory,ui.pbOptionsDownloadOptions } ) ) ;

	auto formats = formatBar( page,ui.lineEditOptions,ui.cbEngineType,ui.pbEntries,advanced ) ;

	auto diskWarn = caption( QString(),page ) ;

	diskWarn->hide() ;

	QPointer< QLabel > diskWarnPtr( diskWarn ) ;
	QPointer< QLineEdit > pathEditPtr( ui.lineEditConfigureDownloadPath ) ;

	auto checkDisk = [ diskWarnPtr,pathEditPtr ](){

		if( !diskWarnPtr || !pathEditPtr ){

			return ;
		}

		const auto path = pathEditPtr->text().trimmed() ;

		if( path.isEmpty() ){

			diskWarnPtr->hide() ;
			return ;
		}

		QStorageInfo info( path ) ;
		const qint64 freeBytes = info.bytesAvailable() ;

		if( info.isValid() && freeBytes > 0 && freeBytes < ( 1LL << 30 ) ){

			diskWarnPtr->setText( QObject::tr( "Low disk space: %1 left" ).arg( formatByteSize( freeBytes ) ) ) ;
			diskWarnPtr->show() ;
		}else{
			diskWarnPtr->hide() ;
		}
	} ;

	new Watch( page,{ QEvent::Show },checkDisk ) ;
	QObject::connect( ui.pbDownload,&QPushButton::clicked,page,checkDisk ) ;

	ui.plainTextEditLogger->setProperty( "modern","log" ) ;

	QFont mono( "Cascadia Mono" ) ;

	mono.setStyleHint( QFont::Monospace ) ;
	mono.setPointSizeF( 9 ) ;

	ui.plainTextEditLogger->setFont( mono ) ;

	class HeroMedallion : public QWidget
	{
	public:
		explicit HeroMedallion( QWidget * parent ) : QWidget( parent )
		{
			this->setFixedSize( 128,128 ) ;
			onThemeChanged( this,[ this ](){ this->update() ; } ) ;
		}
	protected:
		void paintEvent( QPaintEvent * ) override
		{
			const auto& t = tokens() ;
			const QRectF bounds( this->rect() ) ;
			const QPointF c = bounds.center() ;

			QPainter p( this ) ;
			p.setRenderHint( QPainter::Antialiasing ) ;
			p.setRenderHint( QPainter::SmoothPixmapTransform ) ;

			// Subtle warm ambient radial aura behind the center emblem
			QRadialGradient aura( c,62.0 ) ;
			QColor glow = t.accent ;
			glow.setAlpha( t.dark ? 34 : 24 ) ;
			aura.setColorAt( 0.0,glow ) ;
			glow.setAlpha( 0 ) ;
			aura.setColorAt( 1.0,glow ) ;
			p.setPen( Qt::NoPen ) ;
			p.setBrush( aura ) ;
			p.drawEllipse( bounds ) ;

			// Outer subtle orbital ring
			QColor ring = t.border ;
			ring.setAlpha( t.dark ? 110 : 140 ) ;
			p.setPen( QPen( ring,1.0 ) ) ;
			p.setBrush( Qt::NoBrush ) ;
			p.drawEllipse( c,44.0,44.0 ) ;

			// Recessed elevated medallion disk
			p.setPen( QPen( blend( t.border,t.accent,0.22 ),1.0 ) ) ;
			p.setBrush( t.surface ) ;
			p.drawEllipse( c,34.0,34.0 ) ;

			const QPixmap pm = pixmap( QStringLiteral( "download" ),blend( t.muted,t.accent,0.55 ),28 ) ;
			p.drawPixmap( QPointF( c.x() - 14.0,c.y() - 14.0 ),pm ) ;
		}
	} ;

	auto hero = new QWidget( page ) ;
	auto h    = new QVBoxLayout( hero ) ;
	h->setSpacing( 0 ) ;

	auto artWrap = new QHBoxLayout() ;
	artWrap->addStretch() ;
	artWrap->addWidget( new HeroMedallion( hero ) ) ;
	artWrap->addStretch() ;

	auto steps = caption( QObject::tr( "Paste a link, pick a format, press Download" ),hero ) ;
	steps->setAlignment( Qt::AlignCenter ) ;

	auto pills = new QHBoxLayout() ;
	pills->setSpacing( 8 ) ;
	pills->addStretch() ;

	auto makeQuickPill = [ hero ]( const QString& keyText,const QString& labelText,std::function< void() > fn ){

		auto btn = new QPushButton( keyText + QStringLiteral( "  " ) + labelText,hero ) ;
		btn->setProperty( "modern","chip" ) ;
		btn->setCursor( Qt::PointingHandCursor ) ;
		btn->setSizePolicy( QSizePolicy::Maximum,QSizePolicy::Fixed ) ;
		QObject::connect( btn,&QPushButton::clicked,hero,std::move( fn ) ) ;
		return btn ;
	} ;

	QPointer< QPushButton > pasteBtnPtr( ui.pbPasteClipboard ) ;
	QPointer< QWidget > heroPagePtr( page ) ;

	auto pastePill = makeQuickPill( QStringLiteral( "Ctrl+V" ),QObject::tr( "Paste link" ),[ pasteBtnPtr,urlEditPtr ](){

		if( pasteBtnPtr && pasteBtnPtr->isEnabled() ){

			pasteBtnPtr->click() ;
		}else if( urlEditPtr && urlEditPtr->isEnabled() ){

			const QString link = parseWebLink( QApplication::clipboard()->text() ) ;
			if( !link.isEmpty() ){

				urlEditPtr->setText( link ) ;
				urlEditPtr->setFocus() ;
			}
		}
	} ) ;

	auto cmdPill = makeQuickPill( QStringLiteral( "Ctrl+K" ),QObject::tr( "Commands" ),[ heroPagePtr ](){

		if( heroPagePtr ){

			openCommandPalette( heroPagePtr->window() ) ;
		}
	} ) ;

	auto helpPill = makeQuickPill( QStringLiteral( "F1" ),QObject::tr( "Shortcuts" ),[ heroPagePtr ](){

		if( heroPagePtr ){

			toggleShortcuts( heroPagePtr->window() ) ;
		}
	} ) ;

	pills->addWidget( pastePill ) ;
	pills->addWidget( cmdPill ) ;
	pills->addWidget( helpPill ) ;
	pills->addStretch() ;

	// Inline recent downloads strip (shown only on idle hero when history is non-empty)
	auto recentWrap = new QWidget( hero ) ;
	recentWrap->setMaximumWidth( 620 ) ;
	auto rwLay = new QVBoxLayout( recentWrap ) ;
	rwLay->setContentsMargins( 0,0,0,0 ) ;
	rwLay->setSpacing( 6 ) ;

	auto rwHead = new QHBoxLayout() ;
	rwHead->setContentsMargins( 4,0,0,0 ) ;
	auto rwTitle = caption( QObject::tr( "Recent downloads" ),recentWrap ) ;
	auto rwAll = new QPushButton( QObject::tr( "View all" ),recentWrap ) ;
	setRole( rwAll,Role::Ghost,"chevron-right" ) ;
	rwAll->setMinimumHeight( 26 ) ;
	QObject::connect( rwAll,&QPushButton::clicked,recentWrap,[ heroPagePtr ](){

		if( heroPagePtr ){

			openHistoryDrawer( heroPagePtr->window() ) ;
		}
	} ) ;
	rwHead->addWidget( rwTitle ) ;
	rwHead->addStretch( 1 ) ;
	rwHead->addWidget( rwAll ) ;
	rwLay->addLayout( rwHead ) ;

	auto rwList = new QVBoxLayout() ;
	rwList->setContentsMargins( 0,0,0,0 ) ;
	rwList->setSpacing( 6 ) ;
	rwLay->addLayout( rwList ) ;

	auto recentRowWrap = new QHBoxLayout() ;
	recentRowWrap->addStretch( 1 ) ;
	recentRowWrap->addWidget( recentWrap,1 ) ;
	recentRowWrap->addStretch( 1 ) ;

	QPointer< QWidget > recentWrapPtr( recentWrap ) ;
	QPointer< QLabel > rwTitlePtr( rwTitle ) ;
	QPointer< QPushButton > rwAllPtr( rwAll ) ;

	auto rebuildRecent = [ recentWrapPtr,rwList,rwTitlePtr,rwAllPtr,urlEditPtr ](){

		if( !recentWrapPtr ){

			return ;
		}

		if( rwTitlePtr ){ rwTitlePtr->setText( QObject::tr( "Recent downloads" ) ) ; }
		if( rwAllPtr ){ rwAllPtr->setText( QObject::tr( "View all" ) ) ; }

		while( auto * item = rwList->takeAt( 0 ) ){

			if( auto * w = item->widget() ){

				w->deleteLater() ;
			}
			delete item ;
		}

		const auto entries = recentDownloads( 3 ) ;

		if( entries.isEmpty() ){

			recentWrapPtr->hide() ;
			return ;
		}

		for( const auto& e : entries ){

			auto rowCard = card( recentWrapPtr ) ;
			auto rl = new QHBoxLayout( rowCard ) ;
			rl->setContentsMargins( 12,8,8,8 ) ;
			rl->setSpacing( 10 ) ;

			const bool fileExists = !e.filePath.isEmpty() && QFileInfo::exists( e.filePath ) ;
			const QString suffix = QFileInfo( e.filePath ).suffix().toLower() ;
			const bool isAudio = ( suffix == QLatin1String( "mp3" ) || suffix == QLatin1String( "m4a" ) ||
					       suffix == QLatin1String( "opus" ) || suffix == QLatin1String( "flac" ) ||
					       suffix == QLatin1String( "wav" ) || suffix == QLatin1String( "ogg" ) ) ;
			const char * icName = fileExists ? ( isAudio ? "music" : "film" ) : "link" ;

			auto ic = new QLabel( rowCard ) ;
			ic->setPixmap( pixmap( icName,tokens().muted,16 ) ) ;
			ic->setFixedSize( 20,20 ) ;
			ic->setAlignment( Qt::AlignCenter ) ;
			rl->addWidget( ic ) ;

			auto textCol = new QVBoxLayout() ;
			textCol->setContentsMargins( 0,0,0,0 ) ;
			textCol->setSpacing( 1 ) ;

			const QString primary = !e.title.isEmpty() ? e.title : formatShortUrl( e.url ) ;
			auto titleLbl = new QLabel( rowCard ) ;
			titleLbl->setTextFormat( Qt::PlainText ) ;
			titleLbl->setSizePolicy( QSizePolicy::Ignored,QSizePolicy::Preferred ) ;
			titleLbl->setText( titleLbl->fontMetrics().elidedText( primary,Qt::ElideRight,360 ) ) ;
			titleLbl->setToolTip( primary.toHtmlEscaped() ) ;
			textCol->addWidget( titleLbl ) ;

			QStringList parts ;
			const QString site = detectSiteName( e.url ) ;
			if( !site.isEmpty() ){

				parts.append( site ) ;
			}else if( !e.url.isEmpty() ){

				parts.append( formatShortUrl( e.url ) ) ;
			}
			if( e.sizeBytes > 0 ){

				parts.append( formatByteSize( e.sizeBytes ) ) ;
			}
			const QString dt = formatShortDate( e.timestamp ) ;
			if( !dt.isEmpty() ){

				parts.append( dt ) ;
			}
			auto metaLbl = caption( parts.join( QStringLiteral( " · " ) ),rowCard ) ;
			metaLbl->setWordWrap( false ) ;
			textCol->addWidget( metaLbl ) ;
			rl->addLayout( textCol,1 ) ;

			if( fileExists ){

				auto openBtn = new QPushButton( rowCard ) ;
				setRole( openBtn,Role::Icon,"play" ) ;
				openBtn->setToolTip( QObject::tr( "Open" ) ) ;
				const QString fp = e.filePath ;
				QObject::connect( openBtn,&QPushButton::clicked,rowCard,[ fp ](){

					if( QFileInfo::exists( fp ) ){

						QDesktopServices::openUrl( QUrl::fromLocalFile( fp ) ) ;
					}
				} ) ;
				rl->addWidget( openBtn ) ;
			}

			if( !e.url.isEmpty() ){

				auto loadBtn = new QPushButton( rowCard ) ;
				setRole( loadBtn,Role::Icon,"rotate-ccw" ) ;
				loadBtn->setToolTip( QObject::tr( "Load link" ) ) ;
				const QString u = e.url ;
				QObject::connect( loadBtn,&QPushButton::clicked,rowCard,[ urlEditPtr,u ](){

					if( urlEditPtr && urlEditPtr->isEnabled() ){

						urlEditPtr->setText( u ) ;
						urlEditPtr->setFocus() ;
						urlEditPtr->end( false ) ;
					}
				} ) ;
				rl->addWidget( loadBtn ) ;
			}

			rwList->addWidget( rowCard ) ;
		}

		recentWrapPtr->show() ;
	} ;

	onHistoryChanged( recentWrap,rebuildRecent ) ;
	onThemeChanged( recentWrap,rebuildRecent ) ;
	new Watch( recentWrap,{ QEvent::LanguageChange },rebuildRecent ) ;
	rebuildRecent() ;

	h->addStretch() ;
	h->addLayout( artWrap ) ;
	h->addSpacing( 8 ) ;
	h->addWidget( steps ) ;
	h->addSpacing( 14 ) ;
	h->addLayout( pills ) ;
	h->addSpacing( 18 ) ;
	h->addLayout( recentRowWrap ) ;
	h->addStretch() ;

	styleTable( ui.bdTableWidgetList,44 ) ;
	installPlainRows( ui.bdTableWidgetList ) ;

	auto listBar = new QWidget( page ) ;
	auto lb      = new QHBoxLayout( listBar ) ;

	lb->setContentsMargins( 0,4,0,2 ) ;
	lb->setSpacing( 8 ) ;

	lb->addWidget( caption( QObject::tr( "Select a format below, then press Download" ),listBar ),1 ) ;

	auto closeList = new QPushButton( QObject::tr( "Close" ),listBar ) ;

	setRole( closeList,Role::Ghost,"x" ) ;

	lb->addWidget( closeList ) ;

	QPointer< QTableWidget > listTablePtr( ui.bdTableWidgetList ) ;
	QPointer< QPushButton > cancelBtnPtr( ui.pbCancel ) ;

	QObject::connect( closeList,&QPushButton::clicked,listBar,[ listTablePtr,cancelBtnPtr ](){

		if( listTablePtr ){

			listTablePtr->hide() ;
		}

		setBasicListOnly( cancelBtnPtr,false ) ;
	} ) ;

	showTogether( ui.bdTableWidgetList,listBar ) ;

	auto headerRow = new QHBoxLayout() ;

	headerRow->setContentsMargins( 0,0,0,0 ) ;
	headerRow->setSpacing( 12 ) ;
	headerRow->addWidget( heading( QObject::tr( "What do you want to download?" ),page ),1 ) ;

	auto recentBtn = new QPushButton( QObject::tr( "Recent" ),page ) ;

	setRole( recentBtn,Role::Ghost,"history" ) ;
	recentBtn->setToolTip( QStringLiteral( "Ctrl+H" ) ) ;

	QPointer< QWidget > pagePtr( page ) ;

	QObject::connect( recentBtn,&QPushButton::clicked,page,[ pagePtr ](){

		if( pagePtr ){

			openHistoryDrawer( pagePtr->window() ) ;
		}
	} ) ;

	headerRow->addWidget( recentBtn ) ;

	auto filler = new QWidget( page ) ;
	filler->hide() ;

	m->addLayout( headerRow ) ;
	m->addSpacing( 4 ) ;
	m->addWidget( field ) ;
	m->addWidget( batchRow ) ;
	m->addWidget( formats ) ;
	m->addWidget( diskWarn ) ;
	m->addWidget( new StatusCard( page,ui,hero,filler,actions ) ) ;
	m->addWidget( listBar ) ;
	m->addWidget( ui.bdTableWidgetList,1 ) ;
	m->addWidget( ui.plainTextEditLogger,1 ) ;
	m->addWidget( hero,1 ) ;
	m->addWidget( filler,1 ) ;
}
}
