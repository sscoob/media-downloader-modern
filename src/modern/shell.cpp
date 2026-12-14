/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"

#include "ui_mainwindow.h"

#include <QButtonGroup>
#include <QDropEvent>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QMimeData>
#include <QPainter>
#include <QTabBar>
#include <QTimer>
#include <QUrl>

#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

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
				m_brand->setVisible( w == expandedWidth ) ;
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
				b->setShortcut( QKeySequence( Qt::CTRL | static_cast< Qt::Key >( Qt::Key_1 + i ) ) ) ;

				m_group->addButton( b,i ) ;
				m_buttons[ i ] = b ;

				layout->addWidget( b ) ;

				// Not clicked(): screen readers toggle without clicking
				QObject::connect( b,&QPushButton::toggled,[ this,i ]( bool on ){

					if( on ){

						m_tabs->setCurrentIndex( i ) ;
					}
				} ) ;
			}

			QObject::connect( m_tabs,&QTabWidget::currentChanged,this,[ this ]( int i ){

				this->setCurrent( i ) ;
			} ) ;

			new Watch( window,{ QEvent::Resize },[ this ](){ this->updateWidth() ; } ) ;

			this->setCurrent( m_tabs->currentIndex() ) ;
			this->updateWidth() ;
			this->retranslate() ;
		}
		void retranslate()
		{
			for( int i = 0 ; i < pageCount ; i++ ){

				auto b = m_buttons[ i ] ;

				b->setText( this->name( i ) ) ;

				// QAbstractButton::setText drops the shortcut
				b->setShortcut( QKeySequence( Qt::CTRL | static_cast< Qt::Key >( Qt::Key_1 + i ) ) ) ;

				b->setToolTip( this->name( i ) + "  (Ctrl+" + QString::number( i + 1 ) + ")" ) ;
				b->setAccessibleName( this->name( i ) ) ;
			}
		}
		// An orange dot on Download page while a single download runs
		void watchBasicDownload( int page,QPushButton * cancel )
		{
			auto b = m_buttons[ page ] ;

			auto dot = std::make_shared< Ease * >() ;

			*dot = new Ease( b,steady,[ b,dot ](){

				b->setProperty( "badge",( *dot )->value() ) ;
				b->update() ;
			} ) ;

			auto sync = [ cancel,dot ](){

				auto running = cancel->isEnabled() && !cancel->property( "modernListOnly" ).toBool() ;

				( *dot )->to( running ) ;
			} ;

			new Watch( cancel,{ QEvent::EnabledChange },sync ) ;
		}
		// An orange dot while the page has downloads running
		void watchDownloads( int page,QTableWidget * table )
		{
			auto b = m_buttons[ page ] ;

			auto dot = std::make_shared< Ease * >() ;

			*dot = new Ease( b,steady,[ b,dot ](){

				b->setProperty( "badge",( *dot )->value() ) ;
				b->update() ;
			} ) ;

			auto sync = [ table,dot ](){

				auto running = false ;

				for( int i = 0 ; i < table->rowCount() && !running ; i++ ){

					auto item = table->item( i,1 ) ;

					running = item && item->data( StateRole ).toString() == "Running" ;
				}

				( *dot )->to( running ) ;
			} ;

			// Progress reports change the same cells many times a second
			auto timer = new QTimer( b ) ;

			timer->setSingleShot( true ) ;
			timer->setInterval( 150 ) ;

			QObject::connect( timer,&QTimer::timeout,b,sync ) ;

			auto later = [ timer ](){ if( !timer->isActive() ){ timer->start() ; } } ;

			QObject::connect( table->model(),&QAbstractItemModel::dataChanged,b,later ) ;
			QObject::connect( table->model(),&QAbstractItemModel::rowsRemoved,b,later ) ;
			QObject::connect( table->model(),&QAbstractItemModel::modelReset,b,later ) ;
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
			p.setPen( Qt::NoPen ) ;
			p.setBrush( t.hover ) ;
			p.drawRoundedRect( r,10,10 ) ;

			auto rtl = this->layoutDirection() == Qt::RightToLeft ;

			p.setBrush( t.accent ) ;
			p.drawRoundedRect( QRectF( rtl ? r.right() - 3 : r.left(),r.center().y() - 9,3,18 ),1.5,1.5 ) ;
		}
	private:
		QString name( int i ) const
		{
			auto m = m_tabs->tabText( i ) ;

			return m == pages[ i ].english ? pages[ i ].shortName : m ;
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

			auto shade = t.window ;
			shade.setAlpha( 190 ) ;
			p.fillRect( this->rect(),shade ) ;

			auto r = QRectF( this->rect() ).adjusted( 24,24,-24,-24 ) ;
			QPen pen( t.accent,2,Qt::DashLine ) ;
			p.setPen( pen ) ;
			auto fill = t.accent ;
			fill.setAlpha( 20 ) ;
			p.setBrush( fill ) ;
			p.drawRoundedRect( r,18,18 ) ;

			auto f = this->font() ;
			f.setPointSizeF( f.pointSizeF() + 3 ) ;
			f.setWeight( QFont::DemiBold ) ;
			p.setFont( f ) ;
			p.setPen( t.text ) ;
			p.drawText( r,Qt::AlignCenter,m_text ) ;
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

				m_banner->hide() ;
				return false ;
			}

			// Every move over a child is asked again, else the drop is refused there
			if( e->type() == QEvent::DragEnter || e->type() == QEvent::DragMove || e->type() == QEvent::Drop ){

				if( hasActiveOverlay( m_window ) ){

					m_banner->hide() ;
					return false ;
				}

				auto d     = static_cast< QDropEvent * >( e ) ;
				auto links = this->extractLinks( *d->mimeData() ) ;

				if( links.isEmpty() ){

					m_banner->hide() ;
					return false ;
				}

				auto toBatch = links.size() > 1 || m_ui.tabWidget->currentIndex() == 1 ;
				auto target  = toBatch ? m_ui.lineEditBDUrl : this->target() ;

				if( !target->isEnabled() || target->isHidden() ){

					m_banner->hide() ;
					return false ;
				}

				d->setDropAction( Qt::CopyAction ) ;
				d->accept() ;

				if( e->type() == QEvent::Drop ){

					m_banner->hide() ;
					this->dropped( links,toBatch ) ;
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

			if( m.hasUrls() ){

				for( const auto& u : m.urls() ){

					if( u.isLocalFile() ){

						auto path = u.toLocalFile() ;
						QFileInfo fi( path ) ;

						if( fi.isFile() && fi.suffix().compare( "txt",Qt::CaseInsensitive ) == 0 && fi.size() <= 1024 * 1024 ){

							QFile f( path ) ;

							if( f.open( QIODevice::ReadOnly | QIODevice::Text ) ){

								for( const auto& l : webLinks( QString::fromUtf8( f.readAll() ) ) ){

									if( !out.contains( l ) ){

										out.append( l ) ;
									}
								}
							}
						}
					}else{
						auto l = webLink( u.toString() ) ;

						if( !l.isEmpty() && !out.contains( l ) ){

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
	} ;

#ifdef Q_OS_WIN
	void paintTitleBar( QWidget * window )
	{
		auto hwnd = reinterpret_cast< HWND >( window->winId() ) ;

		auto color = []( const QColor& c ){

			return static_cast< COLORREF >( RGB( c.red(),c.green(),c.blue() ) ) ;
		} ;

		const BOOL dark         = tokens().dark ;
		const COLORREF caption  = color( tokens().sidebar ) ;
		const COLORREF text     = color( tokens().text ) ;

		// 20: DWMWA_USE_IMMERSIVE_DARK_MODE, 35: DWMWA_CAPTION_COLOR, 36: DWMWA_TEXT_COLOR
		// Older Windows versions just return an error for these
		DwmSetWindowAttribute( hwnd,20,&dark,sizeof( dark ) ) ;
		DwmSetWindowAttribute( hwnd,35,&caption,sizeof( caption ) ) ;
		DwmSetWindowAttribute( hwnd,36,&text,sizeof( text ) ) ;
	}
#else
	void paintTitleBar( QWidget * )
	{
	}
#endif
}

void buildShell( QWidget * window,Ui::MainWindow& ui,const ShellActions& actions )
{
	window->setMinimumSize( 780,600 ) ;
	window->setMaximumSize( QWIDGETSIZE_MAX,QWIDGETSIZE_MAX ) ;

	ui.tabWidget->tabBar()->hide() ;
	ui.tabWidget->setDocumentMode( true ) ;
	ui.tabWidget->setFocusPolicy( Qt::NoFocus ) ;
	ui.tabWidget->setMinimumSize( 0,0 ) ;
	ui.tabWidget->setMaximumSize( QWIDGETSIZE_MAX,QWIDGETSIZE_MAX ) ;

	buildDownloadPage( ui,actions.openFolder ) ;
	buildBatchPage( ui,actions.retryBatchFailed,actions.clearBatchDone ) ;
	buildPlaylistPage( ui,actions.retryPlaylistFailed,actions.clearPlaylistDone ) ;
	buildLibraryPage( ui ) ;
	buildSettingsPage( ui ) ;
	buildAboutPage( ui ) ;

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
		       { nullptr,ui.pbBDAdd,nullptr },
		       actions.setTrayTooltip ) ;

	revealPages( ui.tabWidget ) ;
	revealPages( ui.tabWidgetConfigure ) ;

	// Styles the other pages while nothing else happens: the first visit is as smooth as the next ones
	QTimer::singleShot( 600,window,[ &ui ](){

		for( int i = 0 ; i < ui.tabWidget->count() ; i++ ){

			auto page = ui.tabWidget->widget( i ) ;

			QTimer::singleShot( 60 * i,page,[ page ](){

				page->ensurePolished() ;

				const auto all = page->findChildren< QWidget * >() ;

				for( auto it : all ){

					it->ensurePolished() ;
				}
			} ) ;
		}
	} ) ;

	// The first page after the window opens
	new Watch( window,{ QEvent::Show },[ &ui ](){

		reveal( ui.tabWidget->currentWidget(),14,steady + 80 ) ;
	} ) ;

	paintTitleBar( window ) ;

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
