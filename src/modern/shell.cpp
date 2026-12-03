/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"

#include "ui_mainwindow.h"

#include <QButtonGroup>
#include <QEvent>
#include <QTabBar>
#include <QTimer>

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
	constexpr int expandedWidth = 208 ;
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
				b->setFocusPolicy( Qt::TabFocus ) ;
				b->setShortcut( QKeySequence( Qt::CTRL | static_cast< Qt::Key >( Qt::Key_1 + i ) ) ) ;

				m_group->addButton( b,i ) ;
				m_buttons[ i ] = b ;

				layout->addWidget( b ) ;

				QObject::connect( b,&QPushButton::clicked,[ this,i ](){

					m_tabs->setCurrentIndex( i ) ;
				} ) ;
			}

			QObject::connect( m_tabs,&QTabWidget::currentChanged,this,[ this ]( int i ){

				this->setCurrent( i ) ;
			} ) ;

			new Watch( window,{ QEvent::Resize },[ this ](){ this->updateWidth() ; } ) ;

			this->setCurrent( m_tabs->currentIndex() ) ;
			this->updateWidth() ;
		}
		void retranslate()
		{
			this->updateWidth( true ) ;
		}
	private:
		QString name( int i ) const
		{
			auto m = m_tabs->tabText( i ) ;

			return m == pages[ i ].english ? pages[ i ].shortName : m ;
		}
		void setCurrent( int current )
		{
			for( int i = 0 ; i < pageCount ; i++ ){

				auto on = i == current ;

				m_buttons[ i ]->setChecked( on ) ;
				m_buttons[ i ]->setIcon( icon( pages[ i ].icon,on ? tokens().accent : tokens().muted ) ) ;
			}
		}
		void updateWidth( bool force = false )
		{
			auto compact = m_window->width() < compactBelow ;

			if( !force && m_ready && compact == m_compact ){

				return ;
			}

			m_ready   = true ;
			m_compact = compact ;

			this->setFixedWidth( compact ? compactWidth : expandedWidth ) ;

			m_brand->setVisible( !compact ) ;

			for( int i = 0 ; i < pageCount ; i++ ){

				auto b = m_buttons[ i ] ;

				auto shortcut = b->shortcut() ;

				b->setText( compact ? QString() : "  " + this->name( i ) ) ;

				// QAbstractButton::setText drops the shortcut
				b->setShortcut( shortcut.isEmpty() ? QKeySequence( Qt::CTRL | static_cast< Qt::Key >( Qt::Key_1 + i ) ) : shortcut ) ;

				b->setToolTip( this->name( i ) + "  (Ctrl+" + QString::number( i + 1 ) + ")" ) ;
				b->setAccessibleName( this->name( i ) ) ;
				b->setProperty( "compact",compact ) ;
				b->style()->unpolish( b ) ;
				b->style()->polish( b ) ;
			}
		}
		QWidget * m_window ;
		QTabWidget * m_tabs ;
		QButtonGroup * m_group ;
		QLabel * m_brand ;
		QPushButton * m_buttons[ pageCount ] ;
		bool m_compact = false ;
		bool m_ready = false ;
	} ;

	QPointer< Sidebar > g_sidebar ;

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

void buildShell( QWidget * window,Ui::MainWindow& ui )
{
	window->setMinimumSize( 780,600 ) ;
	window->setMaximumSize( QWIDGETSIZE_MAX,QWIDGETSIZE_MAX ) ;

	ui.tabWidget->tabBar()->hide() ;
	ui.tabWidget->setDocumentMode( true ) ;
	ui.tabWidget->setFocusPolicy( Qt::NoFocus ) ;
	ui.tabWidget->setMinimumSize( 0,0 ) ;
	ui.tabWidget->setMaximumSize( QWIDGETSIZE_MAX,QWIDGETSIZE_MAX ) ;

	buildDownloadPage( ui ) ;
	buildBatchPage( ui ) ;
	buildPlaylistPage( ui ) ;
	buildLibraryPage( ui ) ;
	buildSettingsPage( ui ) ;
	buildAboutPage( ui ) ;

	auto layout = new QHBoxLayout( ui.centralWidget ) ;

	layout->setContentsMargins( 0,0,0,0 ) ;
	layout->setSpacing( 0 ) ;

	g_sidebar = new Sidebar( window,ui.tabWidget ) ;

	layout->addWidget( g_sidebar ) ;
	layout->addWidget( ui.tabWidget,1 ) ;

	paintTitleBar( window ) ;
}

void retranslateShell()
{
	retranslate() ;

	if( g_sidebar ){

		g_sidebar->retranslate() ;
	}
}
}
