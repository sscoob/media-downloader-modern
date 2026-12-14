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
#include <QGridLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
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
	static const QRegularExpression percent( "(\\d{1,3}(?:\\.\\d+)?)\\s*%" ) ;

	const auto lines = text.split( '\n' ) ;
	const int start = lines.size() > 1 ? 1 : 0 ;

	double m = -1 ;

	for( int i = start ; i < lines.size() ; i++ ){

		const auto line = lines[ i ].trimmed() ;

		if( line.startsWith( "[download] Destination:" ) ||
		    line.startsWith( "Destination:" ) ||
		    line.startsWith( "[Merger]" ) ||
		    line.startsWith( "[ExtractAudio]" ) ||
		    line.contains( "has already been downloaded" ) ){

			continue ;
		}

		auto it = percent.globalMatch( line ) ;

		while( it.hasNext() ){

			m = qBound( 0.0,it.next().captured( 1 ).toDouble(),100.0 ) ;
		}
	}

	return m ;
}

QString webLink( const QString& text )
{
	auto m = text.trimmed() ;

	auto matchedPair = []( QChar a,QChar b ){

		return ( a == '<' && b == '>' ) ||
		       ( a == '"' && b == '"' ) ||
		       ( a == '\'' && b == '\'' ) ||
		       ( a == '(' && b == ')' ) ||
		       ( a == '[' && b == ']' ) ;
	} ;

	// Links copied from chats and documents often come wrapped in matched delimiters
	while( m.size() > 1 && matchedPair( m.front(),m.back() ) ){

		m = m.mid( 1,m.size() - 2 ).trimmed() ;
	}

	if( m.isEmpty() || m.contains( QRegularExpression( "\\s" ) ) ){

		return {} ;
	}

	auto valid = []( const QString& candidate ){

		QUrl url( candidate,QUrl::StrictMode ) ;

		auto web = url.scheme() == "http" || url.scheme() == "https" ;

		return web && url.isValid() && !url.host().isEmpty() ;
	} ;

	if( valid( m ) ){

		return m ;
	}

	// Trailing sentence punctuation like comma or semicolon from pasted text
	while( m.size() > 1 && QString( ",;." ).contains( m.back() ) ){

		m.chop( 1 ) ;

		if( valid( m ) ){

			return m ;
		}
	}

	return {} ;
}

QStringList webLinks( const QString& text )
{
	QStringList out ;
	const auto tokens = text.split( QRegularExpression( "\\s+" ),Qt::SkipEmptyParts ) ;

	for( const auto& tok : tokens ){

		auto link = webLink( tok ) ;

		if( !link.isEmpty() && !out.contains( link ) ){

			out.append( link ) ;
		}
	}

	return out ;
}

bool isPlaylistLink( const QString& text )
{
	auto link = webLink( text ) ;

	if( link.isEmpty() ){

		return false ;
	}

	QUrl u( link ) ;
	auto host = u.host().toLower() ;
	auto path = u.path() ;
	auto query = u.query() ;

	auto isYouTube = host == "youtube.com" || host.endsWith( ".youtube.com" ) || host == "youtu.be" ;

	if( isYouTube ){

		if( path == "/playlist" || path.startsWith( "/playlist/" ) ){

			return true ;
		}

		if( query.contains( "list=" ) && !query.contains( "v=" ) && !path.startsWith( "/watch" ) ){

			return true ;
		}

		if( path.startsWith( "/@" ) || path.startsWith( "/channel/" ) || path.startsWith( "/c/" ) || path.startsWith( "/user/" ) ){

			return true ;
		}
	}

	return false ;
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
		void say( const QString& text )
		{
			m_text = text ;

			auto f = this->font() ;

			f.setWeight( QFont::DemiBold ) ;

			this->setFont( f ) ;

			auto width = QFontMetrics( f ).horizontalAdvance( text ) + 40 ;

			this->resize( qMin( width,qMax( 120,m_host->width() - 48 ) ),38 ) ;
			this->place() ;
			this->show() ;
			this->raise() ;
			this->update() ;

			m_fade->to( 1 ) ;
			m_timer.start( 2200 + 25 * static_cast< int >( text.size() ) ) ;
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
			p.setPen( Qt::NoPen ) ;
			p.setBrush( t.text ) ;
			p.drawRoundedRect( QRectF( this->rect() ).adjusted( 0.5,0.5,-0.5,-0.5 ),19,19 ) ;
			p.setPen( t.window ) ;

			auto text = this->fontMetrics().elidedText( m_text,Qt::ElideRight,this->width() - 32 ) ;

			p.drawText( this->rect(),Qt::AlignCenter | Qt::TextSingleLine,text ) ;
		}
	private:
		void place()
		{
			this->move( ( m_host->width() - this->width() ) / 2,m_host->height() - this->height() - 28 ) ;
		}
		QWidget * m_host ;
		Ease * m_fade ;
		QTimer m_timer ;
		QString m_text ;
	} ;

	QPointer< Toast > g_toast ;
}

void toast( const QString& text )
{
	if( g_toast ){

		g_toast->say( text ) ;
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

namespace
{
	// Runs "f" once after a burst of changes: progress reports change cells many times a second
	std::function< void() > later( QObject * parent,int ms,std::function< void() > f )
	{
		auto timer = new QTimer( parent ) ;

		timer->setSingleShot( true ) ;
		timer->setInterval( ms ) ;

		QObject::connect( timer,&QTimer::timeout,parent,std::move( f ) ) ;

		return [ timer ](){

			if( !timer->isActive() ){

				timer->start() ;
			}
		} ;
	}

	void onTableChange( QTableWidget * t,QObject * owner,const std::function< void() >& f )
	{
		auto m = t->model() ;

		QObject::connect( m,&QAbstractItemModel::dataChanged,owner,f ) ;
		QObject::connect( m,&QAbstractItemModel::rowsInserted,owner,f ) ;
		QObject::connect( m,&QAbstractItemModel::rowsRemoved,owner,f ) ;
		QObject::connect( m,&QAbstractItemModel::modelReset,owner,f ) ;
	}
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

	auto sync = [ t,wrap,label,retryBtn,clearBtn,retryFailed,clearDone ](){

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

				for( int i = 0 ; i < t->rowCount() ; i++ ){

					auto item = t->item( i,1 ) ;

					if( item && item->data( StateRole ).toString() == "Running" ){

						add( progressIn( item->text() ) ) ;
					}
				}
			}

			if( g_basic.busy ){

				add( g_basic.percent ) ;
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
			}else{
				// Items without numbers yet count as not started
				auto pct = qBound( 0.0,sum / count,100.0 ) ;

				m_taskbar.set( m_window,2,pct ) ;

				if( m_setTrayTooltip ){

					m_setTrayTooltip( QObject::tr( "Media Downloader - %1%" ).arg( qRound( pct ) ) ) ;
				}

				if( g_basic.busy && count == 1 ){

					m_ownedTitle = true ;
					m_window->setWindowTitle( QString::number( qRound( pct ) ) + QString::fromUtf8( "% \xe2\x80\x94 Media Downloader" ) ) ;
				}
			}
		}
		QWidget * m_window ;
		QTableWidget * m_batch ;
		QTableWidget * m_playlist ;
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

			trigger->hide() ;

			auto dialog = overlay( host,trigger,500 ) ;

			auto m = new QVBoxLayout( dialog ) ;

			m->setContentsMargins( 26,22,26,22 ) ;
			m->setSpacing( 14 ) ;

			auto title = new QLabel( QObject::tr( "Keyboard shortcuts" ),dialog ) ;

			title->setProperty( "modern","section" ) ;

			m->addWidget( title ) ;

			auto grid = new QGridLayout() ;

			grid->setHorizontalSpacing( 18 ) ;
			grid->setVerticalSpacing( 9 ) ;
			grid->setColumnStretch( 1,1 ) ;

			const QList< QPair< QString,QString > > keys = {
				{ "Ctrl+1 - 6",QObject::tr( "Go to a page" ) },
				{ "Ctrl+L",QObject::tr( "Go to the link box" ) },
				{ "Ctrl+V",QObject::tr( "Paste a copied link, from anywhere" ) },
				{ "Enter",QObject::tr( "Start the download" ) },
				{ "Delete",QObject::tr( "Remove selected items" ) },
				{ "Ctrl+F",QObject::tr( "Search the library" ) },
				{ "F2 / F5",QObject::tr( "Rename or refresh in library" ) },
				{ "Ctrl+,",QObject::tr( "Open settings" ) },
				{ "Ctrl+S",QObject::tr( "Save settings" ) },
				{ "Esc",QObject::tr( "Close a dialog" ) },
				{ "Alt+Left / Right",QObject::tr( "Back or forward between pages" ) },
				{ "F1",QObject::tr( "Show this list" ) } } ;

			for( int i = 0 ; i < keys.size() ; i++ ){

				auto key = new QLabel( keys[ i ].first,dialog ) ;

				key->setProperty( "modern","key" ) ;
				key->setAlignment( Qt::AlignCenter ) ;

				auto what = new QLabel( keys[ i ].second,dialog ) ;

				what->setWordWrap( true ) ;

				grid->addWidget( key,i,0 ) ;
				grid->addWidget( what,i,1 ) ;
			}

			m->addLayout( grid ) ;

			auto close = new QPushButton( QObject::tr( "Close" ),dialog ) ;

			setRole( close,Role::Secondary ) ;

			QObject::connect( close,&QPushButton::clicked,trigger,&QWidget::hide ) ;

			closeOnEscape( dialog,close ) ;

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

void installExtras( QWidget * window,QTabWidget * pages,QTableWidget * batch,QTableWidget * playlist,
		    const QList< QLineEdit * >& links,const QList< QAbstractButton * >& adds,
		    const std::function< void( const QString& ) >& setTrayTooltip )
{
	auto host = pages->parentWidget() ;

	g_toast = new Toast( host ) ;

	new Activity( window,batch,playlist,setTrayTooltip ) ;

	auto history = new History( pages ) ;

	auto sheet = ShortcutSheet::build( host ) ;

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

	shortcut( QKeySequence( Qt::Key_F1 ),[ sheet ](){ sheet->setVisible( sheet->isHidden() ) ; } ) ;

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

		if( add && add->isVisible() && add->isEnabled() ){

			add->click() ;

			toast( QObject::tr( "Added to the list" ) ) ;
		}
	} ) ;
}
}
