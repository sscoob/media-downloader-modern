/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"
#include "version.h"

#include "ui_mainwindow.h"

#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QDropEvent>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QSet>
#include <QShortcut>
#include <QStyle>
#include <QSysInfo>
#include <QTabBar>
#include <QTimer>
#include <QUrl>

#include <memory>

namespace modern
{
namespace
{
	struct Page
	{
		const char * english ;
		const char * shortName ;
		const char * icon ;
	} ;

	// Same order as the tabs, tabManager depends on these indexes
	const Page pages[] = { { "Basic Downloader","Download","download" },
			       { "Batch Downloader","Batch","list-plus" },
			       { "Playlist Downloader","Playlist","list-video" },
			       { "Library","Library","library" },
			       { "Configure","Settings","settings" },
			       { "About","About","info" } } ;

	constexpr int pageCount = 6 ;
	constexpr int expandedWidth = 224 ;
	constexpr int compactWidth = 64 ;
	constexpr int compactBelow = 900 ;

	class Sidebar : public QFrame
	{
	public:
		Sidebar( QWidget * window,QTabWidget * tabs ) :
			QFrame( window ),m_window( window ),m_tabs( tabs ),m_group( new QButtonGroup( this ) )
		{
			this->setProperty( "modern","sidebar" ) ;

			auto layout = new QVBoxLayout( this ) ;

			layout->setContentsMargins( 12,20,12,16 ) ;
			layout->setSpacing( 4 ) ;

			auto brand = new QHBoxLayout() ;

			brand->setContentsMargins( 6,0,0,18 ) ;
			brand->setSpacing( 10 ) ;

			auto logo = new QLabel( this ) ;

			logo->setPixmap( QIcon( ":/media-downloader.png" ).pixmap( 26,26 ) ) ;

			m_brand = new QLabel( "Media Downloader",this ) ;
			m_brand->setProperty( "modern","brand" ) ;
			m_brand->setSizePolicy( QSizePolicy::Ignored,QSizePolicy::Preferred ) ;

			m_marker = new Ease( this,steady + 30,[ this ](){ this->update() ; } ) ;

			m_width = new Ease( this,steady,[ this ](){

				const auto w = qRound( m_width->value() ) ;

				this->setFixedWidth( w ) ;
				const bool expanded = ( w == expandedWidth ) ;
				m_brand->setVisible( expanded ) ;

				if( m_cmdBtn ){

					m_cmdBtn->setText( expanded ? QObject::tr( "Commands" ) : QString() ) ;
				}
			} ) ;

			brand->addWidget( logo ) ;
			brand->addWidget( m_brand,1 ) ;

			layout->addLayout( brand ) ;

			for( int i = 0 ; i < pageCount ; i++ ){

				if( i == 4 ){

					layout->addStretch() ;
				}

				auto b = new QPushButton( this ) ;

				b->setProperty( "modern","nav" ) ;
				b->setCheckable( true ) ;
				b->setCursor( Qt::PointingHandCursor ) ;
				b->setIconSize( { 20,20 } ) ;
				b->setProperty( "iconName",pages[ i ].icon ) ;
				b->setSizePolicy( QSizePolicy::Ignored,QSizePolicy::Fixed ) ;
				b->setFocusPolicy( Qt::TabFocus ) ;

				auto sc = new QShortcut( QKeySequence( Qt::CTRL | static_cast< Qt::Key >( Qt::Key_1 + i ) ),window ) ;
				sc->setContext( Qt::WindowShortcut ) ;
				QObject::connect( sc,&QShortcut::activated,this,[ this,window,i ](){

					if( !hasActiveOverlay( window ) ){

						m_tabs->setCurrentIndex( i ) ;
					}
				} ) ;

				m_group->addButton( b,i ) ;
				m_buttons[ i ] = b ;

				layout->addWidget( b ) ;

				// Not clicked(): screen readers toggle without clicking
				QObject::connect( b,&QPushButton::toggled,this,[ this,i ]( bool on ){

					if( on ){

						m_tabs->setCurrentIndex( i ) ;
					}
				} ) ;
			}

			m_cmdBtn = new QPushButton( this ) ;
			m_cmdBtn->setProperty( "modern","nav" ) ;
			m_cmdBtn->setCursor( Qt::PointingHandCursor ) ;
			m_cmdBtn->setIconSize( { 20,20 } ) ;
			m_cmdBtn->setProperty( "iconName","command" ) ;
			m_cmdBtn->setProperty( "shortcutHint",QStringLiteral( "Ctrl+K" ) ) ;
			m_cmdBtn->setSizePolicy( QSizePolicy::Ignored,QSizePolicy::Fixed ) ;
			m_cmdBtn->setFocusPolicy( Qt::TabFocus ) ;
			layout->addWidget( m_cmdBtn ) ;

			QObject::connect( m_tabs,&QTabWidget::currentChanged,this,[ this ]( int i ){

				this->setCurrent( i ) ;
			} ) ;

			new Watch( window,{ QEvent::Resize },[ this ](){ this->updateWidth() ; } ) ;
			new Watch( this,{ QEvent::LayoutDirectionChange },[ this ](){ this->updateRtl() ; } ) ;

			this->updateRtl() ;
			this->setCurrent( m_tabs->currentIndex() ) ;
			this->updateWidth() ;
			this->retranslate() ;
		}
		QPushButton * commandButton() const
		{
			return m_cmdBtn ;
		}
		void retranslate()
		{
			for( int i = 0 ; i < pageCount ; i++ ){

				auto b = m_buttons[ i ] ;
				const auto label = this->name( i ) ;

				b->setText( label ) ;
				b->setToolTip( label + "  (Ctrl+" + QString::number( i + 1 ) + ")" ) ;
				b->setAccessibleName( label ) ;
			}

			if( m_cmdBtn ){

				const bool expanded = m_window->width() >= compactBelow ;

				m_cmdBtn->setText( expanded ? QObject::tr( "Commands" ) : QString() ) ;
				m_cmdBtn->setToolTip( QObject::tr( "Commands  (Ctrl+K)" ) ) ;
				m_cmdBtn->setAccessibleName( QObject::tr( "Commands" ) ) ;
			}
		}
		QPointer< Ease > makeBadge( QPushButton * b )
		{
			auto slot = std::make_shared< QPointer< Ease > >() ;

			*slot = new Ease( b,steady,[ b,slot ](){

				if( *slot ){

					b->setProperty( "badge",( *slot )->value() ) ;
					b->update() ;
				}
			} ) ;

			return *slot ;
		}
		// An orange dot on Download page while a single download runs
		void watchBasicDownload( int page,QPushButton * cancel )
		{
			auto b   = m_buttons[ page ] ;
			auto dot = this->makeBadge( b ) ;

			auto sync = [ cancel,dot ](){

				if( !dot ){

					return ;
				}

				auto running = cancel->isEnabled() && !cancel->property( "modernListOnly" ).toBool() ;

				dot->to( running ) ;
			} ;

			new Watch( cancel,{ QEvent::EnabledChange },sync ) ;
		}
		// An orange dot while the page has downloads running
		void watchDownloads( int page,QTableWidget * table )
		{
			auto b = m_buttons[ page ] ;

			auto dot = this->makeBadge( b ) ;

			auto sync = [ table = QPointer< QTableWidget >( table ),b,dot ](){

				if( !dot || !table ){

					return ;
				}

				int runningCount = 0 ;

				for( int i = 0 ; i < table->rowCount() ; i++ ){

					auto item = table->item( i,1 ) ;

					if( item && item->data( StateRole ).toString() == "Running" ){

						runningCount++ ;
					}
				}

				if( b->property( prop::badgeCount ).toInt() != runningCount ){

					b->setProperty( prop::badgeCount,runningCount ) ;
					b->update() ;
				}
				dot->to( runningCount > 0 ? 1.0 : 0.0 ) ;
			} ;

			onTableChange( table,b,later( b,150,sync ) ) ;
		}
	protected:
		void paintEvent( QPaintEvent * e ) override
		{
			QFrame::paintEvent( e ) ;

			const auto& t = tokens() ;

			// The marker glides between the buttons, also over the empty space between them
			auto from = qBound( 0,static_cast< int >( m_marker->value() ),pageCount - 1 ) ;
			auto to   = qMin( from + 1,pageCount - 1 ) ;
			auto part = m_marker->value() - from ;

			QRectF a( m_buttons[ from ]->geometry() ) ;
			QRectF b( m_buttons[ to ]->geometry() ) ;

			QRectF r( a.left(),a.top() + ( b.top() - a.top() ) * part,a.width(),a.height() ) ;

			QPainter p( this ) ;

			p.setRenderHint( QPainter::Antialiasing ) ;

			QColor pillBorder = t.border ;
			pillBorder.setAlpha( t.dark ? 150 : 120 ) ;
			p.setPen( QPen( pillBorder,1.0 ) ) ;
			p.setBrush( t.hover ) ;
			p.drawRoundedRect( r.adjusted( 0.5,0.5,-0.5,-0.5 ),10,10 ) ;

			auto rtl = this->layoutDirection() == Qt::RightToLeft ;
			const QRectF marker( rtl ? r.right() - 3 : r.left(),r.center().y() - 9,3,18 ) ;

			// Soft warm glow aura around the sliding accent indicator
			QColor glow = t.accent ;
			glow.setAlpha( t.dark ? 70 : 50 ) ;
			p.setPen( Qt::NoPen ) ;
			p.setBrush( glow ) ;
			p.drawRoundedRect( marker.adjusted( -2.0,-2.0,2.0,2.0 ),3.5,3.5 ) ;

			p.setBrush( t.accent ) ;
			p.drawRoundedRect( marker,1.5,1.5 ) ;
		}
	private:
		static QString shortLabel( int i )
		{
			switch( i ){

			case 0 : return QObject::tr( "Download" ) ;
			case 1 : return QObject::tr( "Batch" ) ;
			case 2 : return QObject::tr( "Playlist" ) ;
			case 3 : return QObject::tr( "Library" ) ;
			case 4 : return QObject::tr( "Settings" ) ;
			case 5 : return QObject::tr( "About" ) ;
			default : return {} ;
			}
		}
		QString name( int i ) const
		{
			auto m = m_tabs->tabText( i ) ;

			return m == pages[ i ].english ? Sidebar::shortLabel( i ) : m ;
		}
		void updateRtl()
		{
			this->setProperty( prop::rtl,this->layoutDirection() == Qt::RightToLeft ) ;
			this->style()->unpolish( this ) ;
			this->style()->polish( this ) ;
		}
		void setCurrent( int current )
		{
			if( current < 0 || current >= pageCount ){

				return ;
			}

			m_buttons[ current ]->setChecked( true ) ;

			if( this->isVisible() ){

				m_marker->to( current ) ;
			}else{
				m_marker->set( current ) ;
			}
		}
		void updateWidth()
		{
			auto compact = m_window->width() < compactBelow ;
			auto width   = compact ? compactWidth : expandedWidth ;

			if( this->isVisible() ){

				m_width->to( width ) ;
			}else{
				m_width->set( width ) ;
			}
		}
		QWidget * m_window ;
		QTabWidget * m_tabs ;
		QButtonGroup * m_group ;
		QLabel * m_brand ;
		QPushButton * m_buttons[ pageCount ] ;
		QPushButton * m_cmdBtn = nullptr ;
		Ease * m_marker ;
		Ease * m_width ;
	} ;

	QPointer< Sidebar > g_sidebar ;

	// Visual overlay shown while dragging link(s) over the window
	class DropBanner : public QWidget
	{
	public:
		DropBanner( QWidget * host ) : QWidget( host ),m_host( host )
		{
			this->setAttribute( Qt::WA_TransparentForMouseEvents ) ;
			this->hide() ;

			new Watch( host,{ QEvent::Resize },[ this ](){

				if( this->isVisible() ){

					this->setGeometry( m_host->rect() ) ;
				}
			} ) ;
		}
		void showHint( const QString& text )
		{
			m_text = text ;
			this->setGeometry( m_host->rect() ) ;
			this->show() ;
			this->raise() ;
			this->update() ;
		}
	protected:
		void paintEvent( QPaintEvent * ) override
		{
			const auto& t = tokens() ;

			QPainter p( this ) ;

			p.setRenderHint( QPainter::Antialiasing ) ;
			p.setRenderHint( QPainter::SmoothPixmapTransform ) ;

			auto shade = t.window ;
			shade.setAlpha( t.dark ? 210 : 195 ) ;
			p.fillRect( this->rect(),shade ) ;

			auto r = QRectF( this->rect() ).adjusted( 24,24,-24,-24 ) ;
			QPen pen( t.accent,2,Qt::DashLine ) ;
			p.setPen( pen ) ;
			auto fill = t.accent ;
			fill.setAlpha( t.dark ? 18 : 14 ) ;
			p.setBrush( fill ) ;
			p.drawRoundedRect( r,18,18 ) ;

			// Centered tactile drop card with circular icon medallion
			const qreal cardW = qMin< qreal >( 380.0,qMax< qreal >( 240.0,r.width() - 48.0 ) ) ;
			const qreal cardH = 148.0 ;
			const QRectF card( r.center().x() - cardW / 2.0,r.center().y() - cardH / 2.0,cardW,cardH ) ;

			p.setPen( QPen( t.border,1.0 ) ) ;
			p.setBrush( t.surface ) ;
			p.drawRoundedRect( card,16,16 ) ;

			const QRectF medallion( card.center().x() - 26.0,card.top() + 24.0,52.0,52.0 ) ;
			QColor medBg = t.accent ;
			medBg.setAlpha( t.dark ? 36 : 26 ) ;
			p.setPen( QPen( t.accent,1.0 ) ) ;
			p.setBrush( medBg ) ;
			p.drawEllipse( medallion ) ;

			const QPixmap pm = pixmap( QStringLiteral( "download" ),t.accent,24 ) ;
			p.drawPixmap( QPointF( medallion.center().x() - 12.0,medallion.center().y() - 12.0 ),pm ) ;

			auto f = this->font() ;
			f.setPointSizeF( f.pointSizeF() + 2.5 ) ;
			f.setWeight( QFont::DemiBold ) ;
			p.setFont( f ) ;
			p.setPen( t.text ) ;
			p.drawText( QRectF( card.left() + 16.0,medallion.bottom() + 14.0,card.width() - 32.0,32.0 ),
				    Qt::AlignCenter | Qt::TextSingleLine,m_text ) ;
		}
	private:
		QWidget * m_host ;
		QString m_text ;
	} ;

	// Links (or a .txt file of links) dropped anywhere on the window land in the right page
	class Drop : public QObject
	{
	public:
		Drop( QWidget * window,Ui::MainWindow& ui ) :
			QObject( window ),m_window( window ),m_ui( ui ),m_banner( new DropBanner( ui.centralWidget ) )
		{
			window->setAcceptDrops( true ) ;
			window->installEventFilter( this ) ;
		}
		bool eventFilter( QObject *,QEvent * e ) override
		{
			if( e->type() == QEvent::DragLeave ){

				m_cachedLinks.clear() ;
				m_hasCache = false ;
				m_banner->hide() ;
				return false ;
			}

			// Every move over a child is asked again, else the drop is refused there
			if( e->type() == QEvent::DragEnter || e->type() == QEvent::DragMove || e->type() == QEvent::Drop ){

				if( hasActiveOverlay( m_window ) ){

					m_cachedLinks.clear() ;
					m_hasCache = false ;
					m_banner->hide() ;
					return false ;
				}

				auto d = static_cast< QDropEvent * >( e ) ;

				if( e->type() == QEvent::DragEnter || !m_hasCache ){

					m_cachedLinks = this->extractLinks( *d->mimeData() ) ;
					m_hasCache    = true ;
				}

				const auto& links = m_cachedLinks ;

				if( links.isEmpty() ){

					if( e->type() == QEvent::Drop ){

						m_cachedLinks.clear() ;
						m_hasCache = false ;
					}

					m_banner->hide() ;
					return false ;
				}

				auto toBatch = links.size() > 1 || m_ui.tabWidget->currentIndex() == 1 ;
				auto target  = toBatch ? m_ui.lineEditBDUrl : this->target() ;

				if( !target->isEnabled() || ( toBatch ? target->isHidden() : !target->isVisible() ) ){

					if( e->type() == QEvent::Drop ){

						m_cachedLinks.clear() ;
						m_hasCache = false ;
					}

					m_banner->hide() ;
					return false ;
				}

				d->setDropAction( Qt::CopyAction ) ;
				d->accept() ;

				if( e->type() == QEvent::Drop ){

					auto droppedLinks = m_cachedLinks ;
					m_cachedLinks.clear() ;
					m_hasCache = false ;
					m_banner->hide() ;
					this->dropped( droppedLinks,toBatch ) ;
				}else{
					auto hint = links.size() > 1
						? QObject::tr( "Drop %1 links to add to Batch" ).arg( links.size() )
						: ( toBatch ? QObject::tr( "Drop link to add to Batch" ) : QObject::tr( "Drop link to download" ) ) ;

					m_banner->showHint( hint ) ;
				}

				return true ;
			}

			return false ;
		}
	private:
		QStringList extractLinks( const QMimeData& m ) const
		{
			QStringList out ;
			QSet< QString > seen ;

			if( m.hasUrls() ){

				for( const auto& u : m.urls() ){

					if( u.isLocalFile() ){

						auto path = u.toLocalFile() ;
						QFileInfo fi( path ) ;

						if( fi.isFile() && fi.suffix().compare( "txt",Qt::CaseInsensitive ) == 0 && fi.size() <= 1024 * 1024 ){

							QFile f( path ) ;

							if( f.open( QIODevice::ReadOnly | QIODevice::Text ) ){

								for( const auto& l : webLinks( QString::fromUtf8( f.readAll() ) ) ){

									if( !seen.contains( l ) ){

										seen.insert( l ) ;
										out.append( l ) ;
									}
								}
							}
						}
					}else{
						auto l = webLink( u.toString() ) ;

						if( !l.isEmpty() && !seen.contains( l ) ){

							seen.insert( l ) ;
							out.append( l ) ;
						}
					}
				}
			}

			if( out.isEmpty() && m.hasText() ){

				out = webLinks( m.text() ) ;
			}

			return out ;
		}
		// The link box a drop goes to, pages without one use the first page
		QLineEdit * target() const
		{
			auto page = m_ui.tabWidget->currentIndex() ;

			return page > 2 ? m_ui.lineEditURL : this->edit() ;
		}
		QLineEdit * edit() const
		{
			auto page = m_ui.tabWidget->currentIndex() ;

			return page == 1 ? m_ui.lineEditBDUrl : page == 2 ? m_ui.lineEditPLUrl : m_ui.lineEditURL ;
		}
		void dropped( const QStringList& links,bool toBatch )
		{
			if( toBatch ){

				m_ui.tabWidget->setCurrentIndex( 1 ) ;
				m_ui.lineEditBDUrl->setText( links.join( ' ' ) ) ;
				m_ui.lineEditBDUrl->setFocus() ;

				if( m_ui.pbBDAdd->isVisible() && m_ui.pbBDAdd->isEnabled() ){

					m_ui.pbBDAdd->click() ;

					if( links.size() > 1 ){

						toast( QObject::tr( "Added %1 links" ).arg( links.size() ) ) ;
					}else{
						toast( QObject::tr( "Added to the list" ) ) ;
					}
				}

				return ;
			}

			if( m_ui.tabWidget->currentIndex() > 2 ){

				m_ui.tabWidget->setCurrentIndex( 0 ) ;
			}

			this->edit()->setText( links.first() ) ;
			this->edit()->setFocus() ;
		}
		QWidget * m_window ;
		Ui::MainWindow& m_ui ;
		DropBanner * m_banner ;
		QStringList m_cachedLinks ;
		bool m_hasCache = false ;
	} ;
}

void buildShell( QWidget * window,Ui::MainWindow& ui,const ShellActions& actions )
{
	window->setMinimumSize( 780,600 ) ;
	window->setMaximumSize( QWIDGETSIZE_MAX,QWIDGETSIZE_MAX ) ;

	if( auto host = ui.tabWidget->parentWidget() ){

		host->setProperty( prop::modern,"host" ) ;
	}

	ui.tabWidget->tabBar()->hide() ;
	ui.tabWidget->setDocumentMode( true ) ;
	ui.tabWidget->setFocusPolicy( Qt::NoFocus ) ;
	ui.tabWidget->setMinimumSize( 0,0 ) ;
	ui.tabWidget->setMaximumSize( QWIDGETSIZE_MAX,QWIDGETSIZE_MAX ) ;

	buildDownloadPage( ui,actions ) ;
	buildBatchPage( ui,actions ) ;
	buildPlaylistPage( ui,actions ) ;
	buildLibraryPage( ui,actions ) ;
	buildSettingsPage( ui,actions ) ;
	buildAboutPage( ui,actions ) ;

	auto layout = new QHBoxLayout( ui.centralWidget ) ;

	layout->setContentsMargins( 0,0,0,0 ) ;
	layout->setSpacing( 0 ) ;

	g_sidebar = new Sidebar( window,ui.tabWidget ) ;

	layout->addWidget( g_sidebar ) ;
	layout->addWidget( ui.tabWidget,1 ) ;

	g_sidebar->watchBasicDownload( 0,ui.pbCancel ) ;
	g_sidebar->watchDownloads( 1,ui.tableWidgetBD ) ;
	g_sidebar->watchDownloads( 2,ui.tableWidgetPl ) ;

	new Drop( window,ui ) ;

	installExtras( window,ui.tabWidget,ui.tableWidgetBD,ui.tableWidgetPl,
		       { ui.lineEditURL,ui.lineEditBDUrl,ui.lineEditPLUrl },
		       { ui.pbDownload,ui.pbBDAdd,ui.pbPLGetList },
		       actions.setTrayTooltip ) ;

	QPointer< QWidget > win( window ) ;
	QPointer< QTabWidget > tabs( ui.tabWidget ) ;
	QPointer< QLineEdit > urlEdit( ui.lineEditURL ) ;
	QPointer< QPushButton > pbDownload( ui.pbDownload ) ;
	QPointer< QCheckBox > monitorCb( ui.cbBDMonitorClipboardContent ) ;
	QPointer< QPushButton > libraryRefresh( ui.pbLibraryRefresh ) ;
	QPointer< QComboBox > themeCombo( ui.comboBoxConfigureDarkTheme ) ;

	auto selectTheme = [ themeCombo ]( const QString& name ){

		if( !themeCombo ){

			return ;
		}

		for( int i = 0 ; i < themeCombo->count() ; i++ ){

			if( themeCombo->itemData( i ).toString().compare( name,Qt::CaseInsensitive ) == 0 ||
			    themeCombo->itemText( i ).compare( name,Qt::CaseInsensitive ) == 0 ){

				themeCombo->setCurrentIndex( i ) ;
				return ;
			}
		}
	} ;

	auto buildCommands = [ win,tabs,urlEdit,pbDownload,monitorCb,libraryRefresh,selectTheme,actions ](){

		QList< PaletteCommand > cmds ;

		auto nav = QObject::tr( "Navigation" ) ;
		auto dls = QObject::tr( "Downloads" ) ;
		auto batchCat = QObject::tr( "Batch" ) ;
		auto plCat = QObject::tr( "Playlist" ) ;
		auto libCat = QObject::tr( "Library" ) ;
		auto appCat = QObject::tr( "Appearance" ) ;
		auto setCat = QObject::tr( "Settings" ) ;
		auto helpCat = QObject::tr( "Help" ) ;

		const struct { const char * id ; QString title ; const char * sc ; const char * icon ; int idx ; } navItems[] = {
			{ "page.download",QObject::tr( "Go to Download" ),"Ctrl+1","download",0 },
			{ "page.batch",QObject::tr( "Go to Batch" ),"Ctrl+2","list-plus",1 },
			{ "page.playlist",QObject::tr( "Go to Playlist" ),"Ctrl+3","list-video",2 },
			{ "page.library",QObject::tr( "Go to Library" ),"Ctrl+4","library",3 },
			{ "page.settings",QObject::tr( "Go to Settings" ),"Ctrl+5","settings",4 },
			{ "page.about",QObject::tr( "Go to About" ),"Ctrl+6","info",5 }
		} ;

		for( const auto& item : navItems ){

			const int idx = item.idx ;
			cmds.append( { item.id,item.title,nav,item.sc,item.icon,[ tabs,idx ](){
				if( tabs ){
					tabs->setCurrentIndex( idx ) ;
				}
			},{} } ) ;
		}

		cmds.append( { "download.paste",QObject::tr( "Paste & download" ),dls,"Ctrl+Shift+V","clipboard-paste",[ tabs,urlEdit,pbDownload ](){
			const auto link = parseWebLink( QApplication::clipboard()->text() ) ;
			if( link.isEmpty() ){
				toast( QObject::tr( "Copy a link first" ) ) ;
				return ;
			}
			if( tabs ){
				tabs->setCurrentIndex( 0 ) ;
			}
			if( urlEdit ){
				urlEdit->setText( link ) ;
				urlEdit->setFocus() ;
			}
			if( pbDownload && pbDownload->isEnabled() ){
				pbDownload->click() ;
			}
		},{} } ) ;

		cmds.append( { "history.open",QObject::tr( "Recent downloads" ),dls,"Ctrl+H","history",[ win ](){
			if( win ){
				openHistoryDrawer( win ) ;
			}
		},{} } ) ;

		cmds.append( { "folder.open",QObject::tr( "Open download folder" ),dls,"Ctrl+O","folder-open",[ actions ](){
			if( actions.openFolder ){
				actions.openFolder() ;
			}
		},{} } ) ;

		cmds.append( { "batch.retry",QObject::tr( "Retry failed in Batch" ),batchCat,QString(),"rotate-ccw",[ actions ](){
			if( actions.retryBatchFailed ){
				const int n = actions.retryBatchFailed() ;
				if( n > 0 ){
					toast( QObject::tr( "Retrying %1 failed" ).arg( n ) ) ;
				}
			}
		},{} } ) ;

		cmds.append( { "batch.clear",QObject::tr( "Clear finished in Batch" ),batchCat,QString(),"eraser",[ actions ](){
			if( actions.clearBatchDone ){
				const int n = actions.clearBatchDone() ;
				if( n > 0 ){
					toast( QObject::tr( "Cleared %1 finished" ).arg( n ) ) ;
				}
			}
		},{} } ) ;

		cmds.append( { "playlist.retry",QObject::tr( "Retry failed in Playlist" ),plCat,QString(),"rotate-ccw",[ actions ](){
			if( actions.retryPlaylistFailed ){
				const int n = actions.retryPlaylistFailed() ;
				if( n > 0 ){
					toast( QObject::tr( "Retrying %1 failed" ).arg( n ) ) ;
				}
			}
		},{} } ) ;

		cmds.append( { "playlist.clear",QObject::tr( "Clear finished in Playlist" ),plCat,QString(),"eraser",[ actions ](){
			if( actions.clearPlaylistDone ){
				const int n = actions.clearPlaylistDone() ;
				if( n > 0 ){
					toast( QObject::tr( "Cleared %1 finished" ).arg( n ) ) ;
				}
			}
		},{} } ) ;

		cmds.append( { "batch.import",QObject::tr( "Import links to Batch" ),batchCat,QString(),"upload",[ actions ](){
			if( actions.importBatchList ){
				actions.importBatchList() ;
			}
		},{} } ) ;

		cmds.append( { "batch.export",QObject::tr( "Export Batch list" ),batchCat,QString(),"download",[ actions ](){
			if( actions.exportBatchList ){
				actions.exportBatchList() ;
			}
		},{} } ) ;

		cmds.append( { "clipboard.toggle",QObject::tr( "Toggle auto-catch clipboard" ),batchCat,QString(),"clipboard-paste",[ monitorCb ](){
			if( monitorCb ){
				monitorCb->toggle() ;
			}
		},{} } ) ;

		cmds.append( { "library.refresh",QObject::tr( "Refresh library" ),libCat,"F5","refresh-cw",[ tabs,libraryRefresh ](){
			if( tabs ){
				tabs->setCurrentIndex( 3 ) ;
			}
			if( libraryRefresh && libraryRefresh->isEnabled() ){
				libraryRefresh->click() ;
			}
		},{} } ) ;

		cmds.append( { "theme.system",QObject::tr( "Theme: System" ),appCat,QString(),"sliders-horizontal",[ selectTheme ](){
			selectTheme( QStringLiteral( "Platform Default" ) ) ;
		},{} } ) ;

		cmds.append( { "theme.dark",QObject::tr( "Theme: Dark" ),appCat,QString(),"sliders-horizontal",[ selectTheme ](){
			selectTheme( QStringLiteral( "Dark" ) ) ;
		},{} } ) ;

		cmds.append( { "theme.pure_dark",QObject::tr( "Theme: Pure Dark" ),appCat,QString(),"sliders-horizontal",[ selectTheme ](){
			selectTheme( QStringLiteral( "Pure Dark" ) ) ;
		},{} } ) ;

		cmds.append( { "theme.light",QObject::tr( "Theme: Light" ),appCat,QString(),"sliders-horizontal",[ selectTheme ](){
			selectTheme( QStringLiteral( "Light" ) ) ;
		},{} } ) ;

		cmds.append( { "motion.toggle",QObject::tr( "Toggle smooth animations" ),appCat,QString(),"toggle-on",[](){
			toggleMotion( !motionEnabled() ) ;
		},{} } ) ;

		cmds.append( { "config.open",QObject::tr( "Open config folder" ),setCat,QString(),"folder",[ actions ](){
			if( actions.openConfigFolder ){
				actions.openConfigFolder() ;
			}
		},{} } ) ;

		cmds.append( { "help.shortcuts",QObject::tr( "Keyboard shortcuts" ),helpCat,"F1","info",[ win ](){
			if( win ){
				toggleShortcuts( win ) ;
			}
		},{} } ) ;

		cmds.append( { "help.sysinfo",QObject::tr( "Copy system info" ),helpCat,QString(),"copy",[](){
			QString appVersion = QStringLiteral( VERSION ) ;
			appVersion.remove( QStringLiteral( ".git_tag" ) ) ;
			const QString info = QStringLiteral(
				"Media Downloader Modern %1\nQt %2\nOS: %3 (%4)\nTheme: %5" )
				.arg( appVersion,
				      QString::fromLatin1( qVersion() ),
				      QSysInfo::prettyProductName(),
				      QSysInfo::currentCpuArchitecture(),
				      tokens().dark ? QStringLiteral( "Dark" ) : QStringLiteral( "Light" ) ) ;
			QApplication::clipboard()->setText( info ) ;
			toast( QObject::tr( "System info copied" ) ) ;
		},{} } ) ;

		return cmds ;
	} ;


	QObject::connect( g_sidebar->commandButton(),&QPushButton::clicked,window,[ win,buildCommands ](){

		if( win && ( !hasActiveOverlay( win ) || isCommandPaletteOpen( win ) ) ){

			openCommandPalette( win,buildCommands() ) ;
		}
	} ) ;

	auto cmdShortcut = new QShortcut( QKeySequence( "Ctrl+K" ),window ) ;
	cmdShortcut->setContext( Qt::WindowShortcut ) ;
	QObject::connect( cmdShortcut,&QShortcut::activated,window,[ win,buildCommands ](){

		if( win && ( !hasActiveOverlay( win ) || isCommandPaletteOpen( win ) ) ){

			openCommandPalette( win,buildCommands() ) ;
		}
	} ) ;

	auto openFolderShortcut = new QShortcut( QKeySequence( "Ctrl+O" ),window ) ;
	openFolderShortcut->setContext( Qt::WindowShortcut ) ;
	QObject::connect( openFolderShortcut,&QShortcut::activated,window,[ win,actions ](){

		if( win && !hasActiveOverlay( win ) && actions.openFolder ){

			actions.openFolder() ;
		}
	} ) ;

	revealPages( ui.tabWidget ) ;
	revealPages( ui.tabWidgetConfigure ) ;

	// Styles the other pages while nothing else happens: the first visit is as smooth as the next ones
	QTimer::singleShot( 600,window,[ tabs ](){

		if( !tabs ){

			return ;
		}

		for( int i = 0 ; i < tabs->count() ; i++ ){

			QPointer< QWidget > page( tabs->widget( i ) ) ;

			QTimer::singleShot( 60 * i,page,[ page ](){

				if( !page ){

					return ;
				}

				page->ensurePolished() ;

				const auto all = page->findChildren< QWidget * >() ;

				for( auto it : all ){

					it->ensurePolished() ;
				}
			} ) ;
		}
	} ) ;

	// The first page after the window opens
	new Watch( window,{ QEvent::Show },[ tabs ](){

		if( tabs ){

			reveal( tabs->currentWidget(),14,steady + 80 ) ;
		}
	} ) ;

	applyWindowChrome( window ) ;

#ifdef MODERN_SNAPSHOTS
	void startSnapshots( QWidget * ) ;

	startSnapshots( window ) ;
#endif
}

void retranslateShell()
{
	retranslate() ;

	if( g_sidebar ){

		g_sidebar->retranslate() ;
	}
}
}
