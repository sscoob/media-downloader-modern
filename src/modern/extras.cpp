/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 *
 *  Small comforts: shortcuts, toasts, taskbar progress, list summaries, search.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QGridLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QShortcut>
#include <QTimer>
#include <QUrl>

#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shobjidl.h>
#endif

namespace modern
{
double progressIn( const QString& text )
{
	return parseProgressIn( text ) ;
}

QString webLink( const QString& text )
{
	return parseWebLink( text ) ;
}

QStringList webLinks( const QString& text )
{
	return parseWebLinks( text ) ;
}

bool isPlaylistLink( const QString& text )
{
	return parseIsPlaylistLink( text ) ;
}

namespace
{
	class Toast : public QWidget
	{
	public:
		Toast( QWidget * host ) : QWidget( host ),m_host( host )
		{
			this->setAttribute( Qt::WA_TransparentForMouseEvents ) ;
			this->hide() ;

			m_actionBtn = new QPushButton( this ) ;
			setRole( m_actionBtn,Role::Ghost ) ;
			m_actionBtn->setCursor( Qt::PointingHandCursor ) ;
			m_actionBtn->setMinimumHeight( 26 ) ;
			m_actionBtn->hide() ;

			QObject::connect( m_actionBtn,&QPushButton::clicked,this,[ this ](){

				if( m_action ){

					auto fn = std::move( m_action ) ;
					m_action = nullptr ;
					fn() ;
				}

				m_fade->to( 0 ) ;
			} ) ;

			m_fade = new Ease( this,steady,[ this ](){

				if( m_fade->value() <= 0 && m_fade->target() <= 0 ){

					this->hide() ;
				}

				this->update() ;
			} ) ;

			m_timer.setSingleShot( true ) ;

			QObject::connect( &m_timer,&QTimer::timeout,this,[ this ](){ m_fade->to( 0 ) ; } ) ;

			new Watch( host,{ QEvent::Resize },[ this ](){ this->place() ; } ) ;
		}
		void say( const QString& text,const QString& actionLabel = QString(),std::function< void() > action = {} )
		{
			m_text = text ;
			m_action = std::move( action ) ;

			const bool hasAction = !actionLabel.isEmpty() ;
			this->setAttribute( Qt::WA_TransparentForMouseEvents,!hasAction ) ;

			m_actionBtn->setText( actionLabel ) ;
			m_actionBtn->setVisible( hasAction ) ;

			auto f = this->font() ;

			f.setWeight( QFont::DemiBold ) ;

			this->setFont( f ) ;

			m_preferredWidth = QFontMetrics( f ).horizontalAdvance( text ) + ( hasAction ? m_actionBtn->sizeHint().width() + 62 : 52 ) ;

			this->place() ;
			this->show() ;
			this->raise() ;
			this->update() ;

			m_fade->to( 1 ) ;
			m_timer.start( ( hasAction ? 3600 : 2200 ) + 25 * static_cast< int >( text.size() ) ) ;
		}
	protected:
		void paintEvent( QPaintEvent * ) override
		{
			const auto& t = tokens() ;

			auto v = m_fade->value() ;

			QPainter p( this ) ;

			p.setRenderHint( QPainter::Antialiasing ) ;
			p.setOpacity( v ) ;
			p.translate( 0,( 1 - v ) * 8 ) ;

			const QRectF pill = QRectF( this->rect() ).adjusted( 1.5,1.5,-1.5,-1.5 ) ;
			const qreal r = pill.height() / 2.0 ;

			// Subtle crisp border + high-contrast pill
			QColor ring = t.dark ? QColor( 255,255,255,48 ) : QColor( 0,0,0,36 ) ;
			p.setPen( QPen( ring,1.0 ) ) ;
			p.setBrush( t.text ) ;
			p.drawRoundedRect( pill,r,r ) ;

			// Tactile orange confirmation dot
			p.setPen( Qt::NoPen ) ;
			p.setBrush( t.accent ) ;
			p.drawEllipse( QPointF( pill.left() + 15.0,pill.center().y() ),3.5,3.5 ) ;

			p.setPen( t.window ) ;

			if( m_actionBtn->isVisible() ){

				auto tr = this->rect().adjusted( 26,0,-( m_actionBtn->width() + 18 ),0 ) ;
				auto text = this->fontMetrics().elidedText( m_text,Qt::ElideRight,qMax( 20,tr.width() ) ) ;
				p.drawText( tr,Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,text ) ;
			}else{
				auto tr = this->rect().adjusted( 26,0,-16,0 ) ;
				auto text = this->fontMetrics().elidedText( m_text,Qt::ElideRight,qMax( 20,tr.width() ) ) ;
				p.drawText( tr,Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,text ) ;
			}
		}
	private:
		void place()
		{
			if( m_preferredWidth > 0 ){

				this->resize( qMin( m_preferredWidth,qMax( 120,m_host->width() - 48 ) ),38 ) ;
			}

			if( m_actionBtn && m_actionBtn->isVisible() ){

				const int btnW = qMax( 56,m_actionBtn->sizeHint().width() ) ;
				m_actionBtn->setGeometry( this->width() - btnW - 8,( this->height() - 26 ) / 2,btnW,26 ) ;
			}

			this->move( ( m_host->width() - this->width() ) / 2,m_host->height() - this->height() - 28 ) ;
		}
		QWidget * m_host ;
		QPushButton * m_actionBtn = nullptr ;
		std::function< void() > m_action ;
		Ease * m_fade ;
		QTimer m_timer ;
		QString m_text ;
		int m_preferredWidth = 0 ;
	} ;

	QPointer< Toast > g_toast ;
}

void toast( const QString& text )
{
	toast( text,QString(),{} ) ;
}

void toast( const QString& text,const QString& actionLabel,std::function< void() > action )
{
	if( g_toast ){

		g_toast->say( text,actionLabel,std::move( action ) ) ;
	}
}

void closeOnEscape( QWidget * container,QAbstractButton * button )
{
	setOverlayCancel( container,button ) ;

	// Only works while "container" is visible, so hidden dialogs never take the key
	auto e = new QShortcut( QKeySequence( Qt::Key_Escape ),container ) ;

	e->setContext( Qt::WindowShortcut ) ;

	QObject::connect( e,&QShortcut::activated,button,[ button ](){

		if( button->isVisible() && button->isEnabled() ){

			button->click() ;
		}
	} ) ;
}

QWidget * listSummaryBar( QTableWidget * t,QWidget * parent,
			  const std::function< int() >& retryFailed,
			  const std::function< int() >& clearDone )
{
	auto wrap = new QWidget( parent ) ;
	auto row = new QHBoxLayout( wrap ) ;

	row->setContentsMargins( 0,0,0,0 ) ;
	row->setSpacing( 8 ) ;

	auto label = caption( QString(),wrap ) ;

	label->setWordWrap( false ) ;
	label->setSizePolicy( QSizePolicy::Maximum,QSizePolicy::Preferred ) ;

	auto retryBtn = new QPushButton( QObject::tr( "Retry failed" ),wrap ) ;
	setRole( retryBtn,Role::Ghost,"rotate-ccw" ) ;
	retryBtn->setMinimumHeight( 26 ) ;
	retryBtn->hide() ;

	auto clearBtn = new QPushButton( QObject::tr( "Clear done" ),wrap ) ;
	setRole( clearBtn,Role::Ghost,"eraser" ) ;
	clearBtn->setMinimumHeight( 26 ) ;
	clearBtn->hide() ;

	if( retryFailed ){

		QObject::connect( retryBtn,&QPushButton::clicked,wrap,[ retryFailed ](){

			auto n = retryFailed() ;

			if( n > 0 ){

				toast( QObject::tr( "Retrying %1 failed" ).arg( n ) ) ;
			}
		} ) ;
	}

	if( clearDone ){

		QObject::connect( clearBtn,&QPushButton::clicked,wrap,[ clearDone ](){

			auto n = clearDone() ;

			if( n > 0 ){

				toast( QObject::tr( "Cleared %1 finished" ).arg( n ) ) ;
			}
		} ) ;
	}

	row->addWidget( label ) ;
	row->addWidget( retryBtn ) ;
	row->addWidget( clearBtn ) ;
	row->addStretch( 1 ) ;

	wrap->hide() ;

	auto sync = [ t = QPointer< QTableWidget >( t ),wrap,label,retryBtn,clearBtn,retryFailed,clearDone ](){

		if( !t ){

			return ;
		}

		int total = 0 ;
		int done = 0 ;
		int running = 0 ;
		int failed = 0 ;

		for( int i = 0 ; i < t->rowCount() ; i++ ){

			auto item = t->item( i,1 ) ;

			auto s = item ? item->data( StateRole ).toString() : QString() ;

			// The playlist banner row has no state
			if( s.isEmpty() ){

				continue ;
			}

			total++ ;

			if( s == "Running" ){

				running++ ;

			}else if( s == "FinishedWithSuccess" ){

				done++ ;

			}else if( s == "FinishedWithError" ){

				failed++ ;
			}
		}

		QStringList parts ;

		parts.append( QObject::tr( "%1 of %2 done" ).arg( done ).arg( total ) ) ;

		if( running ){

			parts.append( QObject::tr( "%1 downloading" ).arg( running ) ) ;
		}

		if( failed ){

			parts.append( QObject::tr( "%1 failed" ).arg( failed ) ) ;
		}

		label->setText( parts.join( QString::fromUtf8( "  \xc2\xb7  " ) ) ) ;
		retryBtn->setVisible( retryFailed && failed > 0 && running == 0 ) ;
		clearBtn->setVisible( clearDone && done > 0 && running == 0 ) ;
		wrap->setVisible( total > 0 ) ;
	} ;

	onTableChange( t,wrap,later( wrap,200,sync ) ) ;

	new Watch( wrap,{ QEvent::LanguageChange },sync ) ;

	sync() ;

	return wrap ;
}

QLineEdit * tableFilter( QTableWidget * t,int column,QWidget * parent )
{
	auto edit = new QLineEdit( parent ) ;

	edit->setProperty( "modernSearch",true ) ;
	edit->setPlaceholderText( QObject::tr( "Search this folder" ) ) ;
	edit->setAccessibleName( QObject::tr( "Search this folder" ) ) ;
	edit->setClearButtonEnabled( true ) ;

	auto searchAction = edit->addAction( icon( "search",tokens().muted ),QLineEdit::LeadingPosition ) ;

	onThemeChanged( edit,[ searchAction ](){

		searchAction->setIcon( icon( "search",tokens().muted ) ) ;
	} ) ;

	auto apply = [ t,edit,column ]( int first,int last ){

		auto text = edit->text().trimmed() ;

		for( int i = first ; i <= last && i < t->rowCount() ; i++ ){

			auto item = t->item( i,column ) ;

			auto match = text.isEmpty() || ( item && item->text().contains( text,Qt::CaseInsensitive ) ) ;

			t->setRowHidden( i,!match ) ;

			// Hidden rows must never remain selected (prevents accidental deletion)
			if( !match ){

				for( int c = 0 ; c < t->columnCount() ; c++ ){

					if( auto cell = t->item( i,c ) ){

						cell->setSelected( false ) ;
					}
				}
			}
		}

		refreshEmptyState( t ) ;
	} ;

	QObject::connect( edit,&QLineEdit::textChanged,t,[ t,apply ](){ apply( 0,t->rowCount() - 1 ) ; } ) ;

	// Rows arrive one by one and get their name after they were inserted
	QObject::connect( t->model(),&QAbstractItemModel::dataChanged,edit,[ apply ]( const QModelIndex& a,const QModelIndex& b ){

		apply( a.row(),b.row() ) ;
	} ) ;

	QObject::connect( t->model(),&QAbstractItemModel::rowsInserted,edit,[ apply ]( const QModelIndex&,int a,int b ){

		apply( a,b ) ;
	} ) ;

	QObject::connect( t->model(),&QAbstractItemModel::rowsRemoved,edit,[ t ](){

		refreshEmptyState( t ) ;
	} ) ;

	QObject::connect( t->model(),&QAbstractItemModel::modelReset,edit,[ t ](){

		refreshEmptyState( t ) ;
	} ) ;

	auto clear = new QShortcut( QKeySequence( Qt::Key_Escape ),edit ) ;

	clear->setContext( Qt::WidgetShortcut ) ;

	QObject::connect( clear,&QShortcut::activated,edit,&QLineEdit::clear ) ;

	return edit ;
}

namespace
{
	struct Basic
	{
		bool busy = false ;
		double percent = -1 ;
	} ;

	Basic g_basic ;

	std::function< void() > g_progressChanged ;

#ifdef Q_OS_WIN
	// The progress on the taskbar button, also seen while the window is minimized
	class Taskbar
	{
	public:
		~Taskbar()
		{
			if( m_list ){

				m_list->Release() ;
			}
		}
		void set( QWidget * window,int state,double percent )
		{
			if( !m_tried ){

				m_tried = true ;

				void * m = nullptr ;

				if( SUCCEEDED( CoCreateInstance( CLSID_TaskbarList,nullptr,CLSCTX_INPROC_SERVER,IID_ITaskbarList3,&m ) ) ){

					m_list = static_cast< ITaskbarList3 * >( m ) ;

					if( FAILED( m_list->HrInit() ) ){

						m_list->Release() ;
						m_list = nullptr ;
					}
				}
			}

			if( !m_list || !window->isVisible() ){

				return ;
			}

			auto hwnd = reinterpret_cast< HWND >( window->winId() ) ;

			const TBPFLAG flags[] = { TBPF_NOPROGRESS,TBPF_INDETERMINATE,TBPF_NORMAL } ;

			if( state != m_state ){

				m_state = state ;

				m_list->SetProgressState( hwnd,flags[ state ] ) ;
			}

			if( state == 2 ){

				m_list->SetProgressValue( hwnd,static_cast< ULONGLONG >( percent * 10 ),1000 ) ;
			}
		}
	private:
		ITaskbarList3 * m_list = nullptr ;
		bool m_tried = false ;
		int m_state = -1 ;
	} ;
#else
	class Taskbar
	{
	public:
		void set( QWidget *,int,double )
		{
		}
	} ;
#endif

	// Everything that is downloading right now, on every page
	class Activity : public QObject
	{
	public:
		Activity( QWidget * window,QTableWidget * batch,QTableWidget * playlist,
			  std::function< void( const QString& ) > setTrayTooltip ) :
			QObject( window ),m_window( window ),m_batch( batch ),m_playlist( playlist ),
			m_setTrayTooltip( std::move( setTrayTooltip ) )
		{
			auto update = later( this,250,[ this ](){ this->update() ; } ) ;

			onTableChange( batch,this,update ) ;
			onTableChange( playlist,this,update ) ;

			g_progressChanged = update ;

			new Watch( window,{ QEvent::Show },update ) ;
		}
		~Activity() override
		{
			g_progressChanged = nullptr ;
		}
	private:
		void update()
		{
			int count = 0 ;
			int remaining = 0 ;
			int known = 0 ;
			double sum = 0 ;

			auto add = [ & ]( double percent ){

				count++ ;

				if( percent >= 0 ){

					known++ ;
					sum += percent ;
				}
			} ;

			for( auto t : { m_batch,m_playlist } ){

				if( !t ){

					continue ;
				}

				for( int i = 0 ; i < t->rowCount() ; i++ ){

					auto item = t->item( i,1 ) ;

					if( !item ){

						continue ;
					}

					const auto st = item->data( StateRole ).toString() ;

					if( st == QLatin1String( "Running" ) ){

						add( parseProgressIn( item->text() ) ) ;
						remaining++ ;
					}else if( st == QLatin1String( "Not Started" ) ){

						remaining++ ;
					}
				}
			}

			if( g_basic.busy ){

				add( g_basic.percent ) ;
				remaining++ ;
			}

			auto busy = count > 0 ;

			// Ask for attention when everything is finished while the user looks elsewhere
			if( m_busy && !busy && !m_window->isActiveWindow() ){

				QApplication::alert( m_window ) ;
			}

			m_busy = busy ;

			if( !busy ){

				m_taskbar.set( m_window,0,0 ) ;

				if( m_setTrayTooltip ){

					m_setTrayTooltip( QStringLiteral( "Media Downloader" ) ) ;
				}

				if( m_ownedTitle ){

					m_ownedTitle = false ;
					m_window->setWindowTitle( QStringLiteral( "Media Downloader" ) ) ;
				}

			}else if( known == 0 ){

				m_taskbar.set( m_window,1,0 ) ;

				if( m_setTrayTooltip ){

					m_setTrayTooltip( QObject::tr( "Media Downloader - Downloading" ) ) ;
				}

				if( m_ownedTitle ){

					m_ownedTitle = false ;
					m_window->setWindowTitle( QStringLiteral( "Media Downloader" ) ) ;
				}
			}else{
				// Items without numbers yet count as not started
				auto pct = qBound( 0.0,sum / count,100.0 ) ;

				m_taskbar.set( m_window,2,pct ) ;

				if( m_setTrayTooltip ){

					m_setTrayTooltip( QObject::tr( "Media Downloader - %1%" ).arg( qRound( pct ) ) ) ;
				}

				m_ownedTitle = true ;
				const auto pctInt = qRound( pct ) ;

				if( remaining > 1 ){

					m_window->setWindowTitle( QString::fromUtf8( "%1% (%2 left) \xe2\x80\x94 Media Downloader" ).arg( pctInt ).arg( remaining ) ) ;
				}else{
					m_window->setWindowTitle( QString::fromUtf8( "%1% \xe2\x80\x94 Media Downloader" ).arg( pctInt ) ) ;
				}
			}
		}
		QWidget * m_window ;
		QPointer< QTableWidget > m_batch ;
		QPointer< QTableWidget > m_playlist ;
		std::function< void( const QString& ) > m_setTrayTooltip ;
		Taskbar m_taskbar ;
		bool m_busy = false ;
		bool m_ownedTitle = false ;
	} ;

	class ShortcutSheet
	{
	public:
		static QWidget * build( QWidget * host )
		{
			auto trigger = new QWidget( host ) ;

			trigger->setMaximumWidth( 0 ) ;
			trigger->hide() ;

			auto dialog = overlay( host,trigger,560 ) ;

			auto m = new QVBoxLayout( dialog ) ;

			m->setContentsMargins( 26,22,26,22 ) ;
			m->setSpacing( 14 ) ;

			auto title = new QLabel( QObject::tr( "Keyboard shortcuts" ),dialog ) ;

			title->setProperty( "modern","section" ) ;

			m->addWidget( title ) ;

			auto scroll = new QScrollArea( dialog ) ;

			scroll->setWidgetResizable( true ) ;
			scroll->setFrameShape( QFrame::NoFrame ) ;
			scroll->setMaximumHeight( 360 ) ;

			auto content = new QWidget( scroll ) ;
			auto grid = new QGridLayout( content ) ;

			grid->setContentsMargins( 0,0,4,0 ) ;
			grid->setHorizontalSpacing( 16 ) ;
			grid->setVerticalSpacing( 9 ) ;
			grid->setColumnStretch( 1,1 ) ;
			grid->setColumnStretch( 3,1 ) ;

			const QList< QPair< QString,QString > > keys = {
				{ "Ctrl+1 - 6",QObject::tr( "Go to a page" ) },
				{ "Ctrl+K",QObject::tr( "Open command palette" ) },
				{ "Ctrl+L",QObject::tr( "Go to the link box" ) },
				{ "Ctrl+V",QObject::tr( "Paste a copied link, from anywhere" ) },
				{ "Ctrl+Shift+V",QObject::tr( "Paste & start download" ) },
				{ "Enter",QObject::tr( "Start the download" ) },
				{ "Delete",QObject::tr( "Remove selected items" ) },
				{ "Ctrl+F",QObject::tr( "Search this page" ) },
				{ "Ctrl+H",QObject::tr( "Recent downloads" ) },
				{ "Ctrl+O",QObject::tr( "Open download folder" ) },
				{ "F2 / F5",QObject::tr( "Rename or refresh in library" ) },
				{ "Ctrl+,",QObject::tr( "Open settings" ) },
				{ "Ctrl+S",QObject::tr( "Save settings" ) },
				{ "Esc",QObject::tr( "Close a dialog" ) },
				{ "Alt+Left / Right",QObject::tr( "Back or forward between pages" ) },
				{ "F1",QObject::tr( "Show this list" ) } } ;

			const int half = ( keys.size() + 1 ) / 2 ;

			for( int i = 0 ; i < keys.size() ; i++ ){

				const int rowIdx = i % half ;
				const int colBase = ( i / half ) * 2 ;

				auto key = new QLabel( keys[ i ].first,content ) ;

				key->setProperty( "modern","key" ) ;
				key->setAlignment( Qt::AlignCenter ) ;

				auto what = new QLabel( keys[ i ].second,content ) ;

				what->setWordWrap( true ) ;

				grid->addWidget( key,rowIdx,colBase ) ;
				grid->addWidget( what,rowIdx,colBase + 1 ) ;
			}

			scroll->setWidget( content ) ;
			m->addWidget( scroll ) ;

			auto close = new QPushButton( QObject::tr( "Close" ),dialog ) ;

			setRole( close,Role::Secondary ) ;

			QObject::connect( close,&QPushButton::clicked,trigger,&QWidget::hide ) ;

			closeOnEscape( dialog,close ) ;

			auto prevFocus = std::make_shared< QPointer< QWidget > >() ;

			new Watch( trigger,{ QEvent::ShowToParent,QEvent::HideToParent },[ trigger,close,prevFocus ](){

				if( !trigger->isHidden() ){

					*prevFocus = QApplication::focusWidget() ;
					QPointer< QPushButton > btn( close ) ;
					QTimer::singleShot( 0,close,[ btn ](){

						if( btn ){

							btn->setFocus( Qt::ShortcutFocusReason ) ;
						}
					} ) ;
				}else if( *prevFocus && ( *prevFocus )->isVisible() ){

					( *prevFocus )->setFocus() ;
					prevFocus->clear() ;
				}
			} ) ;

			auto row = new QHBoxLayout() ;

			row->addStretch() ;
			row->addWidget( close ) ;

			m->addSpacing( 4 ) ;
			m->addLayout( row ) ;

			return trigger ;
		}
	} ;

	// The mouse back/forward buttons and Alt+Left/Right navigate page history
	class History : public QObject
	{
	public:
		History( QTabWidget * pages ) : QObject( pages ),m_pages( pages ),m_current( pages->currentIndex() )
		{
			QObject::connect( pages,&QTabWidget::currentChanged,this,[ this ]( int i ){

				if( !m_navigating && m_current >= 0 && m_current != i ){

					m_back.append( m_current ) ;
					m_forward.clear() ;

					if( m_back.size() > 20 ){

						m_back.removeFirst() ;
					}
				}

				m_current = i ;
			} ) ;

			qApp->installEventFilter( this ) ;
		}
		void back()
		{
			if( m_back.isEmpty() || hasActiveOverlay( m_pages->window() ) ){

				return ;
			}

			m_navigating = true ;

			m_forward.append( m_current ) ;
			m_pages->setCurrentIndex( m_back.takeLast() ) ;

			m_navigating = false ;
		}
		void forward()
		{
			if( m_forward.isEmpty() || hasActiveOverlay( m_pages->window() ) ){

				return ;
			}

			m_navigating = true ;

			m_back.append( m_current ) ;
			m_pages->setCurrentIndex( m_forward.takeLast() ) ;

			m_navigating = false ;
		}
		bool eventFilter( QObject * o,QEvent * e ) override
		{
			if( e->type() == QEvent::MouseButtonPress ){

				auto btn = static_cast< QMouseEvent * >( e )->button() ;

				if( btn == Qt::BackButton || btn == Qt::ForwardButton ){

					auto w = qobject_cast< QWidget * >( o ) ;

					if( w && w->window() == m_pages->window() && !hasActiveOverlay( m_pages->window() ) ){

						if( btn == Qt::BackButton ){

							this->back() ;
						}else{
							this->forward() ;
						}

						return true ;
					}
				}
			}

			return false ;
		}
	private:
		QTabWidget * m_pages ;
		QList< int > m_back ;
		QList< int > m_forward ;
		int m_current ;
		bool m_navigating = false ;
	} ;
}

void reportBasicProgress( bool busy,double percent )
{
	if( g_basic.busy == busy && qFuzzyCompare( g_basic.percent + 2,percent + 2 ) ){

		return ;
	}

	g_basic = { busy,percent } ;

	if( g_progressChanged ){

		g_progressChanged() ;
	}
}

namespace
{
	QPointer< QWidget > g_shortcutSheet ;
}

void toggleShortcuts( QWidget * host )
{
	if( !host || !g_shortcutSheet ){

		return ;
	}

	QWidget * win = host->window() ? host->window() : host ;

	if( g_shortcutSheet->isHidden() ){

		if( !hasActiveOverlay( win ) ){

			g_shortcutSheet->show() ;
		}
	}else{
		g_shortcutSheet->hide() ;
	}
}

void installExtras( QWidget * window,QTabWidget * pages,QTableWidget * batch,QTableWidget * playlist,
		    const QList< QLineEdit * >& links,const QList< QAbstractButton * >& adds,
		    const std::function< void( const QString& ) >& setTrayTooltip )
{
	auto host = pages->parentWidget() ;

	g_toast = new Toast( host ) ;

	new Activity( window,batch,playlist,setTrayTooltip ) ;

	auto history = new History( pages ) ;

	auto sheet = ShortcutSheet::build( host ) ;
	g_shortcutSheet = sheet ;

	auto shortcut = [ window ]( const QKeySequence& key,std::function< void() > f ){

		auto e = new QShortcut( key,window ) ;

		e->setContext( Qt::WindowShortcut ) ;

		QObject::connect( e,&QShortcut::activated,window,std::move( f ) ) ;

		return e ;
	} ;

	// The link box of the page that is open, the first page has the default one
	auto linkPage = [ pages,links ](){

		auto i = pages->currentIndex() ;

		if( i < 0 || i >= links.size() ){

			pages->setCurrentIndex( 0 ) ;

			i = 0 ;
		}

		return i ;
	} ;

	shortcut( QKeySequence( Qt::Key_F1 ),[ window ](){ toggleShortcuts( window ) ; } ) ;

	shortcut( QKeySequence( "Ctrl+," ),[ window,pages ](){

		if( !hasActiveOverlay( window ) ){

			pages->setCurrentIndex( 4 ) ;
		}
	} ) ;

	shortcut( QKeySequence( "Alt+Left" ),[ history ](){ history->back() ; } ) ;
	shortcut( QKeySequence( "Alt+Right" ),[ history ](){ history->forward() ; } ) ;

	shortcut( QKeySequence( "Ctrl+L" ),[ window,links,linkPage ](){

		if( hasActiveOverlay( window ) ){

			return ;
		}

		auto e = links[ linkPage() ] ;

		if( e->isVisible() && e->isEnabled() ){

			e->setFocus( Qt::ShortcutFocusReason ) ;
			e->selectAll() ;
		}
	} ) ;

	shortcut( QKeySequence( "Ctrl+H" ),[ window ](){

		if( !hasActiveOverlay( window ) || isHistoryDrawerOpen( window ) ){

			openHistoryDrawer( window ) ;
		}
	} ) ;

	shortcut( QKeySequence::Find,[ window,pages ](){

		if( hasActiveOverlay( window ) ){

			return ;
		}

		const int idx = pages->currentIndex() ;

		if( idx == pageIndex( PageIndex::Download ) ){

			return ;
		}

		auto page = pages->currentWidget() ;

		if( !page ){

			return ;
		}

		QLineEdit * target = nullptr ;

		for( auto edit : page->findChildren< QLineEdit * >() ){

			if( edit->property( "modernSearch" ).toBool() && edit->isVisible() && edit->isEnabled() ){

				target = edit ;
				break ;
			}
		}

		if( !target && idx == pageIndex( PageIndex::Library ) ){

			target = page->findChild< QLineEdit * >() ;
		}

		if( target && target->isVisible() && target->isEnabled() ){

			target->setFocus( Qt::ShortcutFocusReason ) ;
			target->selectAll() ;
		}
	} ) ;

	shortcut( QKeySequence( "Ctrl+Shift+V" ),[ window,pages,links,adds ](){

		if( hasActiveOverlay( window ) ){

			return ;
		}

		const int i = pages->currentIndex() ;
		const QString raw = QApplication::clipboard()->text() ;

		if( i == 1 ){

			const auto all = parseWebLinks( raw ) ;

			if( all.isEmpty() ){

				toast( QObject::tr( "Copy a link first" ) ) ;
				return ;
			}

			auto e = links.value( 1 ) ;
			auto add = adds.value( 1 ) ;

			if( e && e->isVisible() && e->isEnabled() && add && add->isVisible() && add->isEnabled() ){

				e->setText( all.join( ' ' ) ) ;
				add->click() ;

				toast( all.size() > 1 ? QObject::tr( "Added %1 links" ).arg( all.size() ) : QObject::tr( "Added to the list" ) ) ;
			}

			return ;
		}

		const QString link = parseWebLink( raw ) ;

		if( link.isEmpty() ){

			toast( QObject::tr( "Copy a link first" ) ) ;
			return ;
		}

		const int targetIdx = ( i == 2 ) ? 2 : 0 ;

		if( i != targetIdx ){

			pages->setCurrentIndex( targetIdx ) ;
		}

		auto e = links.value( targetIdx ) ;

		if( e && e->isVisible() && e->isEnabled() ){

			e->setText( link ) ;
			e->setFocus( Qt::ShortcutFocusReason ) ;

			if( auto btn = adds.value( targetIdx ) ){

				if( btn->isEnabled() && btn->isVisible() ){

					btn->click() ;
				}
			}
		}
	} ) ;

	// Text boxes keep their own Ctrl+V, this one only runs while none of them has the focus
	shortcut( QKeySequence::Paste,[ window,pages,links,adds ](){

		if( hasActiveOverlay( window ) ){

			return ;
		}

		auto i = pages->currentIndex() ;

		if( i < 0 || i >= links.size() ){

			return ;
		}

		auto e = links[ i ] ;

		if( !e->isVisible() || !e->isEnabled() ){

			return ;
		}

		auto raw = QApplication::clipboard()->text() ;
		auto add = adds.value( i ) ;

		// Batch supports pasting multiple links at once
		if( i == 1 && add && add->isVisible() && add->isEnabled() ){

			auto all = webLinks( raw ) ;

			if( all.isEmpty() ){

				toast( QObject::tr( "Copy a link first" ) ) ;
				return ;
			}

			e->setText( all.join( ' ' ) ) ;
			add->click() ;

			if( all.size() > 1 ){

				toast( QObject::tr( "Added %1 links" ).arg( all.size() ) ) ;
			}else{
				toast( QObject::tr( "Added to the list" ) ) ;
			}

			return ;
		}

		auto link = webLink( raw ) ;

		if( link.isEmpty() ){

			toast( QObject::tr( "Copy a link first" ) ) ;

			return ;
		}

		e->setText( link ) ;
		e->setFocus( Qt::ShortcutFocusReason ) ;
	} ) ;
}
}
